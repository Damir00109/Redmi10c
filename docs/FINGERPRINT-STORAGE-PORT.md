# Silead TA storage: why mainline load/save is a no-op, and the HAL port plan

Дата: 2026-12-05. Ветка: `v7.3.0`.

## Короткий вывод

Mainline `ta-load` **не может загрузить или сохранить шаблон**, потому что
TA (`sileadta`) в нашей сессии находится в состоянии
`fp_storage_normal_style() == 0` **и** `fp_impl_use_extern_template_buf() == 0`.
В этом состоянии:

- `0x1c LOAD_TEMPLATE` → `fp_impl_load_template()` возвращает `0`
  **без добавления шаблона** (молчаливый no-op);
- `0x1d SAVE_TEMPLATE` → `-1032` (ветка `bc5c: beq 0xbce8` в TA,
  сразу после `bl 0x36174 fp_storage_normal_style`).

Поэтому `AUTH_STEP (0x05)` всегда `-1023` (`QUALITY_COVERAREA_FAILED`):
в auth-DB TA нет ни одного шаблона, какой бы палец ни прикладывали.
Захват кадров (`0x02`/`0x52`) при этом полностью исправен — TA сама
владеет SPI-контроллером.

Это не лечится `sec_id`, `id`, путём `LOAD_USER_DB`, ключом keymaster,
`INIT2`-именем, `0x1a`-конфигом или сырым `.dat` (всё проверено).

## Что проверено (2026-12-05)

- TA идентична Android: md5 `sileadta.mdt` = `0db2a39d…`, `b02` = `78b4b007…`
  (наши `/lib/firmware/fp/sileadta.*` и `/vendor/firmware_mnt/image/`).
- `init2` флаги: `0x00200038`, **бит 0 = 0**. Бит 0 считается как
  `fp_storage_normal_style()`, см. `fp_impl_init2` @0xb9d4:
  `if (normal_style) flags |= 1;`.
- `0x1b INIT2` — modified-команда; production передаёт строку
  **`"silead@fp"`** (9 байт, `strlen`), а не имя TA. Проверено: флаги
  не меняются, но это правильный payload.
- `0x11 LOAD_USER_DB(path)` вызывает `fp_storage_set_tpl_path()`
  (`0xb3a4`), но `normal_style` от пути не зависит.
- `0x1a UPDATE_CFG` с dumped `silead.cfg` (19993 Б) принимается
  (`status=0`), но бит 0 не поднимает; при этом ломает capture
  (все `0x02` → `-1018`). Откатано.
- `SET_KEY_DATA (0x30)` до/после `INIT2` — без разницы.
- `--raw` (без `sec_id`) — TA всё равно no-op.
- Production INIT op (`silfp_cmd_init`, vtable+0x70 @0x39c60) шлёт:
  1. `0x20 SET_SPI_DEV` — **строку** `g_init.dev` (`"silead_spi"`),
     длина `strlen(dev)`;
  2. `0x0e INIT` — `(delay, speed, dev_id, reg)` из `SIFP_IOC_INIT`.
  Наш kernel-драйвер отдаёт `delay=100, speed=4800000, dev_id=6, reg=0`
  → TA отвечает `-1007 CONFIG_INVALID`. PoC-аргументы
  `(0x80064, 0x493e00, 0x64000, 0)` TA принимает, поэтому пока
  используются они. Это значит, что vendor `SIFP_IOC_INIT`/`silfp_dev_init`
  заполняет `reg`/`delay` иначе, и наш AP-драйвер неполный.
- `silfp_storage_getif` (TA, @0x914, magic `0x511eadaa`) возвращает
  TA-internal интерфейс; `fp_storage_normal_style` (@0x36174) вызывает
  его callback. Плагин отдаёт `0` в нашей среде.

## Почему это блокер

Storage-плагин TA — это не файлы на AP и не keymaster-ключ. Это
TA-internal REE-слой, которому нужен **AP-side сервис/протокол**
(в vendor HAL это `silfp_impl_load_user_db`, `silfp_storage_*`,
`silfp_ree_*`). В mainline `qseecom_fp.c` есть только синхронный
`qcom_scm_qseecom_app_send`; listener/REE-протокола нет.

## План port'а vendor HAL (выбран пользователем)

### Вариант A (минимальный): bionic + vendor HAL + shim QSEECom

1. Собрать bionic-sysroot из `out/target/product/fog` LOS-дерева:
   `linker64`, `libc.so`, `libm.so`, `libdl.so`, `libc++.so`, `liblog.so`,
   `libutils.so`, `libcutils.so`, `libhardware.so`, `libion.so`,
   `libhidlbase.so`, `libhidltransport.so`.
2. Реализовать `/dev/qseecom`-совместимый слой (misc или CUSE) поверх
   `qcom_scm_qseecom_app_send`:
   - `QSEECOM_IOCTL_SEND_CMD_REQ`;
   - `QSEECOM_IOCTL_SEND_MODFD_CMD_REQ` (phys/ION offset);
   - `QSEECOM_IOCTL_REGISTER_LISTENER` / `SET_LISTENER`.
3. Запустить `fingerprint.silead.default.so` (+ `libsl_fp_impl.so`,
   `libQSEEComAPI.so`) в bionic-chroot на устройстве.
4. Маленький bionic-клиент вызывает `silfp_finger_init` →
   `silfp_finger_enroll` → `silfp_finger_authenticate` (или
   `hw_get_module("fingerprint")`), чтобы не тянуть HIDL/hwbinder.

### Вариант B (точечный): только storage-протокол

Реверс `silfp_storage_getif` + `silfp_ree_*` и реализация того же
протокола в `ta-load`/userspace. Меньше кода, но дольше реверс.

### Критерий успеха

`init2 flags` bit0 = 1 (или extern bit), `0x1d SAVE_TEMPLATE` возвращает
размер шаблона (а не `-1032`), `0x1c` реально добавляет шаблон,
`AUTH_STEP` на правильном пальце → `0` и `AUTH_OK fid=…`.

## Полезные адреса (TA, реконструированный ELF)

- `fp_ta_main_entry_point` 0x2c00, таблица команд 0x2d82.
- `0x1c LOAD_TEMPLATE` handler 0x32a4 → `fp_impl_load_template` 0xbb8c.
- `0x1d SAVE_TEMPLATE` handler 0x3308 → `fp_impl_save_template` 0xbc30.
- `0x1b INIT2` handler 0x323a → `fp_impl_init2` 0xb9d4.
- `fp_storage_normal_style` 0x36174, `silfp_storage_getif` 0x914.
- `silfp_algo_auth_add_tpl` 0x19368, `silfp_algo_auth` 0x185a0.
- `fp_impl_auth_step` 0xa878; ошибки `-1021/-1022/-1023` — 0xa904..0xa92a.

## Как реконструировать TA

`tools/`-скрипт не нужен: `.mdt` — ELF32 ARM, `.b00..b07` — сегменты по
`p_offset` из program headers. См. `cache`/`/tmp/opencode/ta` этой сессии.

## 2026-12-06: vendor HAL доведён до TA-auth (`-1023`), storage всё ещё блокер

Собран и запущен vendor HAL (`libsl_fp_impl.so`) в bionic-chroot поверх
`/dev/qseecom-fp`. `silfp_finger_init()` возвращает **0**, HAL проходит
весь init (cfg/INIT/INIT2/versions/OTP/keymaster) и переходит в worker.

Что было исправлено на этом шаге:

1. `libQSEEComAPI`-шим: вендорская библиотека **обнуляет shared buffer
   после каждой команды** и держит `sb_size = requested + 0x80`. HAL
   проверяет `sb[1]` после `send_modified`; наш leftover физ.адрес давал
   `-1013`. Теперь sb обнуляется, `sb_size`/маппинг как у вендора.
2. `app_id` стал полем `QSEECom_handle` (HAL параллельно грузит
   `keymaster64`/`keymaster`; глобальный id перетирался).
3. mainline `silead_fp.c`: добавлен poll-mode контракт вендорского
   драйвера — очередь событий и `read()` (1 байт; IRQ кладёт
   `SIFP_NETLINK_IRQ=1`), `write()` для инъекции события, плюс ioctl'ы
   `ACQ/RLS_SPI`, `WAKELOCK`, `PROC_NODE`, `GET_VER`, `PKG_SIZE`,
   `SCR_STATUS`, `SET_FEATURE`, `DBG_LEVEL`, `KEY_EVENT`, `DEBUG`.

Проверено живым тапом (клиент `tools/hal-port/authcall.c`, chroot,
`set_active_group(0, "/data/vendor_de/0/fpdata")`):

```
0x11 LOAD_USER_DB(path)        rsp[4]=0
0x1c LOAD_TEMPLATE(id, 2 Б)    rsp[4]=0     (no-op, как в ta-load)
0x38                            rsp[4]=4
0x02 CAPTURE                    rsp[4]=0     (кадр снят)
0x05 AUTH_STEP                  rsp[4]=-1023 (QUALITY_COVERAREA_FAILED)
```

Вывод: **весь AP/HAL-слой теперь исправен** — QSEECom-ABI, ION,
dev-контракт, worker/notify, захват кадра. Оставшийся блокер тот же и
лежит в TA: в этой сессии `fp_storage_normal_style()==0`, поэтому
`0x1c` ничего не добавляет в auth-DB, а `0x1d` невозможен. HAL грузит
шаблон по id (2 байта в `0x1c`) и ожидает, что TA читает его из своей
secure-БД, а не из AP-файла.

Следующие шаги (когда будет отдельная сессия):
- понять, что включает storage-плагин TA (какой TZ-сервис/флаг), сравнить
  последовательность init с Android-логом qseecom;
- либо патчить TA на extern-template путь и заставить HAL присылать
  полный `.dat` в `0x1c`/`0x05`;
- файлы AP-стороны уже готовы: `silead.tpl` (id `0x7f98b44f`,
  93184 Б) + `f7f98b44f.dat` в `/lib/firmware/fp`, HAL-пути
  `/data/vendor_de/0/fpdata`, `/data/silead/fp`, `/data/system/silead`.
