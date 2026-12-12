# Шаблон и extern-путь (only-TZ) — рабочие заметки

## 1. Что уже известно

### 1.1. Два гейта `fp_impl_load_template` (0xbb8c)

```
if (use_extern_template_buf)      -> silfp_algo_auth_add_tpl(id, buf, len)  ; без расшифровки
else if (fp_storage_normal_style() == 0) -> return 0 (no-op)
else                              -> tpl_buffer + fp_util_decrypt + add
```

- `use_extern_template_buf` = `cfg+0x1b4 bit0` (field `0x6400000F`),
  читается через `fp_impl_use_extern_template_buf` (0xd7b4).
- `fp_storage_normal_style` (0x36174) при заглушке возвращает **0**:
  `silfp_storage_getif` заполняет iface `0x15d980` заглушками, первая
  (`+8 = 0xa74`) — `movs r0,#0; bx lr`.
- Следствие: в этой сборке `0x1c` — **no-op** (живой тест это
  подтверждает); работает только extern-ветка с plaintext-шаблоном.

### 1.2. `silfp_algo_auth_add_tpl` (0x19368) и `list_add` (0x183a4)

- требует `r0` (id/handle) != 0 и `r1` (template buffer) != 0;
- вызывает `[algostate+0x74](tpl_buf, 1, &out_len/out_ptr)`;
- затем зовёт внутренний `list_add` (0x183a4) с `r0 = id`, `r1 = out`;
- `list_add` ищет свободный слот из 5 (`+0x84, +0x88, +0x8c, +0x90,
  +0x94`), кладёт туда шаблон, id — в `+0x98 + idx*4`, увеличивает
  `+0xac` (счётчик), возвращает новое значение счётчика; если все
  5 слотов заняты — `-1033` (`mvn r0,#0x408`).

`[algostate+0x74]` — парсер/валидатор шаблона. Он входит в набор
функций алгоритма `algostate+0x48..`, который инициализирует
`silfp_algo_init` (0x17828) через `SLFP_AlgInit` при `INIT2`
(см. `2026-12-10-power-spi.md` §3.9); `SetNaviParam` пишет в
статическую navi-структуру `0x17d4f0`, а не в algostate. То есть
после `INIT2` extern-путь (`0x1c` + `0x6400000F=1`) располагает
валидным парсером.

### 1.3. `SAVE_TEMPLATE` (0x1d) и `GET_TPL`

`fp_impl_save_template(tpl_id, out_len)` (0xbc30):

- если `fp_storage_normal_style() == 0` → `return -1032`
  (`0xfffffbf8`), `*len = 0` (проверено по дизасму: 0xbc5a `beq 0xbce8`,
  там `movw r5,#0xfbf8; str r0,[r4]`);
- иначе `silfp_algo_enroll_get_tpl(&len)` → `fp_util_encrypt` → буфер.

То есть **вытащить шаблон через 0x1d нельзя** в нашей сборке
(style==0). Это же подтвердил живой прогон.

### 1.4. `fp_util_decrypt` и ключ

- `fp_util_internal_decrypt` ждёт `[32 B checksum][data]`.
- `0x35b18` использует `qsee_cipher_*` с ключом/IV из
  `0x180144`/`0x180148` → `aes_key` (0x127a80) и `aes_iv` (0x127b00).
- `f7f98b44f.dat` (93184 B = 32 + 16·n) **не расшифровывается** этими
  AES-128-CBC/ECB (проверено: мусор, энтропия 8). Значит, `.dat` —
  не TA-слой, а HAL/storage-слой (свой ключ/`sec_id`), либо другой режим.

### 1.5. Что HAL отправляет в 0x1c

- `docs/FINGERPRINT-STORAGE-PORT.md`: HAL отправляет **94208 B**
  (`0x17000`) при `id=0x7f98b44f`, а файл `.dat` — 93184 B.
  Разница 1024 B — вероятно, HAL-заголовок/выравнивание.
- `0x1c` в TA получает `dlen`, id и буфер; при storage=0 — no-op.

## 2. Вывод по only-TZ (исправлено 2026-12-10, по дизасму)

- **Persistent only-TZ** (шаблон в TEE между загрузками) в этой TA
  невозможен: storage-методы — заглушки, `0x1d` = -1032, `0x1c` = no-op.
- **Extern only-TZ** возможен только с **plaintext-шаблоном** (флаг
  `0x6400000F=1`): `0x1c` тогда зовёт `auth_add_tpl` без расшифровки.
  `.dat` из Android зашифрован HAL-слоем — не подходит.
- **Session-only only-TZ — ДА, статически работает**: `enroll_end`
  (0x09) вызывает `silfp_algo_enroll_end` (0x18270), а тот при
  `status >= 0`, `algostate+0x80 != 0`, прогрессе `+0xb6 >= 100` и
  живом `silfp_algo_get_tpl([+0x48],0)` делает `list_add` (0x183a4) —
  кладёт шаблон в **тот самый** auth-список `+0x84/+0x98/+0xac`,
  который читает `silfp_algo_auth` (0x185a0, при `+0xac == 0` → -1031).

Почему в живых прогонах после enroll был `-1031`:
1. `ta-load` **в начале каждого запуска делает UNLOAD** («fresh TA»),
   значит отдельные запуски enroll и auth — это разные инстансы TA,
   `.bss` (algostate) обнулён;
2. `0x11 LOAD_USER_DB` при `style==0` идёт в storage-путь и вызывает
   `silfp_algo_auth_release` (0x18200) — список освобождается,
   `+0xac = 0`;
3. `0x1c LOAD_TEMPLATE` при `style==0` — no-op (список не меняет).

Итог: **один процесс, один инстанс TA, без 0x11 и без UNLOAD** —
enroll → auth должен дать `-1023` (пороги/качество) или match,
но не `-1031`. Это ключевой живой тест (см. `2026-12-10-next-tests.md`).


## 3. Что проверить/добить

- [x] ~~Подтвердить, что `SetNaviParam` пишет в `algostate`~~ —
  опровергнуто: `SetNaviParam` пишет в статическую структуру
  `0x17d4f0`; vtable algostate инициализирует `SLFP_AlgInit` при
  `INIT2` (power-spi §3.9).
- [ ] Понять формат plaintext-шаблона: заголовок, размер, checksum.
      Источники: `silfp_algo_get_tpl_buffer` (max = `cfg+0x190 + 0x2f`),
      `silfp_algo_get_tpl`, `silfp_algo_auth_add_tpl`.
- [x] ~~`0x57 TEST_DUMP_DATA` может отдать plaintext-шаблон~~ —
  проверено: 0x57 дампит **кадр** (`fp_impl_img_dump` +
  `fp_util_encrypt_dump_img` + `fp_util_simple_crypt`), шаблона там нет.
- [ ] Снять QSEECom-трейс HAL на Android при enroll/auth: какие байты
      реально уходят в `0x1c`/`0x1d` (`.dat` или уже расшифрованный буфер).
- [ ] Если найден plaintext — собрать пакет `UPDATE_CFG` с extern=1
      (field `0x6400000F`) и проверить `0x1c` на живом TA.

## 4. Session-only PoC (план, исправлен)

Критично: **всё в одном запуске/инстансе TA**, без `0x11` и без
повторного LOAD/UNLOAD между enroll и auth.

1. `INIT` (`SIFP_IOC_INIT`-аргументы: delay/speed/dev_id/reg).
2. `INIT2` (config) — проверить, что вернул 0, а не -1007.
3. `0x07 ENROLL_START` (args 0).
4. Цикл: `0x02(0,0/1)` capture → `0x08` step (4-байтовый result).
   Успех: `step>0 && result==0`; гнать до прогресса 100.
5. `0x09 ENROLL_END(status=0, id)`: `status` — **не отрицательный**.
6. `0x04 AUTH_START`, затем `0x02` capture и `0x05 AUTH_STEP`.
7. Ожидание:
   - `-1031` → список не пополнился (прогресс не 100 / `+0x80==0` /
     `get_tpl==0` / статус в 0x09 < 0 / между шагами был 0x11/UNLOAD);
   - `-1023` → шаблон в списке есть, не прошли пороги/качество;
   - `>=0` → match (номер шаблона/score в ответе).
8. Если нужен повторный auth — только в том же процессе, иначе
   шаблон снова потеряется (`.bss` TA).

Проверка «жив ли список»: после `0x09` сразу `0x05` без нового
capture — если `-1024`/`-1023`, список не пуст; `-1031` — пуст.
