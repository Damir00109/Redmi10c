# Следующие живые тесты (когда будет телефон)

## A. Питание / SPI / QUP

1. Холодный бут (не `fastboot boot`), Ubuntu slot B.
2. Регулятор:
   ```
   cat /sys/kernel/debug/regulator/regulator_summary | grep -A3 l9
   ```
   ожидаем: `pm6125_l9` enabled, HPM, ~1.8 V.
3. GPIO:
   ```
   cat /sys/kernel/debug/gpio | grep -E "gpio-83|gpio-100|gpio-104"
   ```
   до INIT: reset=high, irq=input, avdd=?;
   после INIT/`0x0e`: reset high, avdd high (как в вендоре).
4. SPI:
   ```
   dmesg | grep -iE "geni-spi|spi5|4a94000"
   cat /proc/device-tree/soc@0/spi@4a94000/status   # disabled
   ```
   не должно быть probe SE5.
5. IRQ:
   ```
   cat /proc/interrupts | grep -E "msmgpio.*83|silead"
   ```
   один IRQ, без всплесков вне касания.
6. ESD/SPI:
   ```
   ta-load ... idlepoll 50
   ```
   без пальца: `0x38=4`, `0x02=0`; `-1026`/`-1035` — проблема линка.

## B. Проверка UPDATE_CFG (пороги/extern)

**Исправлено (2026-12-10):** поля сдвинуты на 1 относительно ранних
записей. Правильно: порог0 = `0x64000007` (`cfg+0x1a0`), порог1 =
`0x64000008` (`cfg+0x1a1`), extern = `0x6400000F` (`cfg+0x1b4`).
Скрипт `ta_cfg_pkg.py` уже обновлён; полная карта —
`2026-12-10-cfg-fields.md`.

Пакет:
```
python3 worklog/ta_cfg_pkg.py --thr0 0 --thr1 0 --extern 1 \
        --out /tmp/update_cfg.bin
```
Отправить `0x1a` modified с буфером 56 B (data offset 0, length 56).
Ожидаемо: `status=0` (TA всегда 0), затем:
- `0x1c LOAD_TEMPLATE` с **dummy 4 B**:
  - если extern включился, TA вызовет парсер и вернёт ошибку
    (не `0`-no-op), например `-1016`;
  - если нет — снова `0` (no-op).
- `0x05 AUTH_STEP` после enroll: если шаблон в списке, `-1023`
  (quality); если списка нет, `-1031`.
- `0x1d SAVE_TEMPLATE`: если storage всё ещё 0 — `-1032`; extern
  не включает storage, так что `-1032` ожидаем.

**Важно:** `0x1a` с `silead.cfg` ранее ломал capture (`0x02=-1018`);
проверить, что минимальный пакет не ломает `0x02`.

## C. Чистый enroll → auth (разрешить -1031 vs -1023)

**Главное:** всё в одном запуске ta-load (или отдельном процессе),
**без UNLOAD/повторного LOAD** и **без `0x11 LOAD_USER_DB`**:
`ta-load` в начале каждого запуска делает UNLOAD → `.bss` TA
(algostate) обнуляется, и шаблон из предыдущего запуска теряется.
Именно поэтому прошлые прогоны давали `-1031`.

Порядок в одном процессе:
1. LOAD (один раз).
2. `0x20 SET_SPI_DEV` ("silead_spi"), `0x0e INIT` — проверить статус 0.
3. `0x1b INIT2` — проверить, что не `-1007`.
4. `0x07 ENROLL_START(0)`.
5. Тапать до `0x08` с прогрессом 100 (`step=100/result=0`).
6. `0x09 ENROLL_END(status=0, id)`.
   **Обязательно status=0.** В стоковом HAL при включённом 0x1d-пути
   (`S != 0`) ошибка 0x1d превращается в `status=-1`, и TA не добавляет
   шаблон. У нас `S == 0`, поэтому HAL 0x1d не зовёт, но raw-клиенту
   всё равно нельзя вставлять 0x1d перед 0x09 (он вернёт `-1032`).
7. `0x04 AUTH_START`, свежий кадр `0x02`, `0x05 AUTH_STEP`.
8. Зафиксировать:
   - `0x05 = -1031` → список пуст: проверить, что прогресс был 100,
     `status` в 0x09 не отрицательный, и что не было `0x11`;
   - `0x05 = -1023` → шаблон в списке есть (session-only работает),
     проблема только в качестве/порогах;
   - `>=0` → match.
9. Не делать `0x1d` (ожидаем `-1032`) и `0x1c` (ожидаем 0/no-op)
   между enroll и auth — они не помогут.

Это ключевой тест для only-TZ: он покажет, возможен ли session-only
без storage/extern.

## D. Снять точный буфер `0x1c` с Android HAL

На Android (root) с `qseecom_trace.c`:
- заенроллить палец;
- перехватить `QSEECom_send_modified_cmd` для `0x1c`:
  - длина, id, первые 64 байта буфера;
  - сравнить с `f7f98b44f.dat` (93184 B) и `silead.tpl` (1016 B).
- Цель: понять, HAL отправляет `*.dat` как есть или уже расшифрованный
  буфер/с 1024-байтным заголовком (в логах было 94208).

## E. Проверить IRQ-пульс при reset

Вендорский `silfp_hw_reset`:
- reset low → **IRQ GPIO output high** → 5 ms → reset high →
  **IRQ GPIO output low** → 3 ms.
Mainline сейчас только `irq_ignore` + disable IRQ.
Попробовать добавить raw-пульс IRQ в `silead_fp_hw_reset`, проверить
ложные фронты/`WAIT_IRQ` и `0x02`.
