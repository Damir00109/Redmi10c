# Auth-результат и статусы TA (only-TZ)

## 1. HAL-цикл auth (`silfp_auth_command`, 0x254a4)

Упрощённо:

```
silfp_impl_auth_start()                 // 0x04
loop (retry):
    silfp_impl_capture_image(0, i)      // 0x02
    st = silfp_impl_auth_step(...)      // 0x05
    if (st < 0) {
        if (st in [-1024..-1021])       // quality/mistouch
            -> "touch by mistake", exit
        else
            retry / wait finger up
    } else {
        -> match; notice; exit
    }
silfp_impl_auth_end()                   // 0x06
```

Точные ветки:
- `st < 0` → `silfp_stats_auth_mismatch`, retry.
- `st >= 0` → `silfp_stats_auth_match`.
- `st & ~3 == -1024` (т.е. -1024/-1023/-1022/-1021) →
  `silfp_cust_touch_by_mistake` и выход.
- `-1031` (`0xfffffbf9`) — отдельная ветка «auth mismatch»:
  `silfp_cust_auth_mismatch`, notice с нулевым результатом.

## 2. Коды, которые важно различать

| код | смысл для AP |
|---|---|
| `>= 0` | матч (auth OK) |
| `-1021` | quality < `cfg+0x1a0` (coverage в норме) |
| `-1022` | coverage < `cfg+0x1a1` (quality в норме) |
| `-1023` | обе метрики ниже порогов / mistouch |
| `-1024` | quality fail (прочее) |
| `-1031` | нет совпадения/нет шаблона |
| `-1018` | capture: качество/подвижность (не SPI timeout) |
| `-1026` | capture: SPI timeout |
| `-1035` | ESD latch |

Пороги — поля UPDATE_CFG `0x64000007` (`cfg+0x1a0`) и
`0x64000008` (`cfg+0x1a1`); см. `2026-12-10-cfg-fields.md`
(в ранних записях номера были на 1 меньше).

Для only-TZ-клиента достаточно `rx[4]` (TA status): `>=0` — матч,
`-1021..-1024` — качество, `-1031` — нет матча/шаблона.

## 3. Где именно результат

- Ответ TA (`r9` = буфер ответа) для шаговых команд:
  ```
  resp[0x00] (u32) = value
  resp[0x10] (u32) = status
  ```
  Для `0x05 AUTH_STEP` value — **id совпавшего шаблона**
  (`silfp_algo_auth` пишет его в `*out` в match-ветке, 0x1867a–0x18682);
  диспетчер заранее кладёт 0, поэтому при mismatch там 0.
  Для `0x08 ENROLL_STEP` value — прогресс/шаг.
  Для остальных команд `resp[0x10]` — статус.
- `fp_impl_auth_step` вызывает `silfp_algo_auth(image, out, &m1, &m2)`
  и затем `fp_util_sync_auth_result(r0,r1,status)`.
- `fp_util_sync_auth_result` — тонкая обёртка над customer-callback
  `[0x15d100+0x54]`; если callback нет → `-1014`.
- HAL получает результат через свой notice/callback; для raw-клиента
  достаточно `resp[0]` (id) и `resp[4]` (status, т.е. байт 0x10).

## 5. Формат notify (HAL → AP)

`silfp_notify_send_authenticated_notice(w0, w1, result)` собирает
88-байтное уведомление:

```
+0x00 u32 event = 5            // AUTHENTICATED
+0x04 u32 (memset 0)
+0x08 u32 w1                   // ret/status
+0x0c u32 w0                   // auth_id
+0x10 .. +0x54  result[0x45]   // копия из TA/HAL
```

и вызывает глобальный notify-callback `[0x64000+2280]`. Если callback
не зарегистрирован, уведомление просто теряется; статус `0x05`
при этом остаётся доступен.

`silfp_auth_command` для mismatch зануляет 0x45-байтный result и шлёт
notice с `-1031`; для match — заполняет result (fid/score и т.п.,
точный layout ещё не разобран).

Для raw-клиента:
- match/no-match — по `rx[4]` (байт 0x10) от `0x05`;
- id совпавшего шаблона — по `rx[0]` (match-ветка);
- score/cover — в ответе не отдаются, только через notify/callback
  или разбор 0x45.

## 4. Вывод для only-TZ


- Статус `0x05` — надёжный индикатор match/no-match; формат полного
  результата (id/score) завязан на customer-callback, которого в
  mainline-сессии может не быть.
- Если нужен score/id, надо либо реализовать callback, либо
  разобрать `silfp_notify_send_authenticated_notice` и формат
  0x45-байтного результата (HAL `silfp_auth_command`).
- Для отладки: `-1023` — не «нет шаблона», а quality/mistouch;
  `-1031` — именно нет матча/шаблона.
