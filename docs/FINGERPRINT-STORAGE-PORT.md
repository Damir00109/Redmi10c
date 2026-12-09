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

## 2026-12-06 (продолжение): шаблон доходит до TA, но TA его игнорирует

Stock-HAL с устройства (`/vendor/lib64/libsl_fp_impl.so`) **байт-в-байт
совпадает** с LOS-блобом (md5 `bef0da0a…`), так что версия HAL ни при чём.

### Формат `silead.tpl`

`silfp_storage_get_idlist` → загрузчик (0x40e80) принимает только два
размера файла: **1016** (`0x3f8`, текущий формат) и **972** (`0x3cc`,
старый). Android-файл — **980** байт (972-структура + 8 байт), этот
загрузчик считает его невалидным: база обнуляется, `f<id>.dat` не
читается, и HAL уходит в ветку «пустая БД» (`0x1c` с id 0).

Скрипт `tools/hal-port/make-tpl1016.py` пересобирает 980-байтный файл в
1016-байтный формат (те же записи + пересчитанная контрольная сумма по
алгоритму HAL: сумма чётных + сумма нечётных байт по 0..0x3f3, fold
16 бит, инверсия, u32 @0x3f4). С ним HAL:

```
read silead.tpl (1016)                      ok
open f7f98b44f.dat                          ok
0x1c LOAD_TEMPLATE dlen=94208               rsp[4]=0
     sb[3]=0x16c08 (len), sb[4]=0x7f98b44f (id)
0x1c LOAD_TEMPLATE dlen=4096 (empty path)   rsp[4]=0
```

То есть **полный шаблон с AP-стороны теперь доставляется в TA**.

### Почему auth всё равно `-1023`

TA-функция `fp_impl_load_template` (0xbb8c) сначала вызывает 0xd7b4 —
это `ctx[0x1b4] & 1`, флаг `use_extern_template_buf`. Если он 0, а
`fp_storage_normal_style()` тоже 0, функция возвращает 0, **не вызывая
`silfp_algo_auth_add_tpl`** (0x19368). Оба флага в нашей сессии нулевые.

Enroll-путь (после патча HAL, см. ниже) проходит все 12 шагов
(`0x02 CAPTURE` + `0x08 step`, финальный `rsp[4]=100`), но
`0x09 ENROLL_END` возвращает **-1016**, и `AUTH_STEP (0x05)` в той же
сессии остаётся `-1023`: шаблон в auth-DB не попадает, потому что
финализация enroll тоже упирается в storage.

`0x36 UPDATE_CFG` с актуальным Android-конфигом (md5 `2eda3787…`,
19993 Б) стабильно возвращает `-1013`.

### Патчи HAL (chroot)

`tools/hal-port/patch-hal.sh` применяет два патча к
`libsl_fp_impl.so`:

1. `0x3f6c4` — пропустить ION-ioctl (memfd);
2. `0x2ca20` — пропустить проверку keymaster-challenge в
   `silfp_enroll_enroll` (без keymaster-TA enroll иначе сразу падает).

После этого `authcall enrollauth` доходит до 12 шагов enroll, но
финальный `0x09` — `-1016`.

### Итог

AP/HAL-слой закрыт полностью: QSEECom, ION, dev, worker, notify,
загрузка `.dat`, доставка шаблона в TA. Оставшийся барьер — **TA
storage/REE** (`fp_storage_normal_style`/`use_extern_template_buf`),
который нельзя включить с AP без реверса TEE-протокола; патч TA
исключён — образ подписан.

## 2026-12-06 (ещё продолжение): keymaster built-in найден, но storage не включает

Снят эталонный трафик HAL↔TA **на самом Android** (`qseecom_trace.c`,
LD_LIBRARY_PATH-обёртка над `/vendor/lib64/libQSEEComAPI.so`). Отличия
от chroot были только в одном месте: после `0x1b INIT2` Android HAL
грузит **keymaster64** (built-in TEE app, не `.mdt`), получает ключ
командой `0x205` и шлёт в `sileadta` **`0x30 SET_KEY_DATA`** (152 Б).

Что сделано:
- в `qseecom_fp.c` добавлен `QSEECOM_FP_IOCTL_QUERY` →
  `qcom_scm_qseecom_app_get_id()` (APP_LOOKUP built-in TA);
- шим `QSEECom_start_app`: если `.mdt` нет, делает `FP_QUERY` и работает
  с built-in `app_id`;
- исправлен `send_cmd`: вендор **не обнуляет sb, если `rcv_buf` внутри
  sb** (ответ keymaster лежит в `sb+0x40`); наш шим обнулял и HAL видел
  нулевой ключ, поэтому пропускал `0x30`.

Результат в mainline:
```
built-in app keymaster64 id=1
SEND 0x205 -> key blob (0x98), идентичен Android
SEND_MOD 0x30 (dlen 4096, sb[3]=0x98)   -> ok
0x1c LOAD_TEMPLATE dlen=94208, id=0x7f98b44f -> rsp[4]=0
AUTH_STEP 0x05 -> -1023
```
То есть даже с тем же ключом и полным шаблоном TA не добавляет его в
auth-DB. `0x09 ENROLL_END` по-прежнему `-1016`.

Вывод: `fp_storage_normal_style`/`use_extern_template_buf` завязаны не
на keymaster-ключ, а на TEE-storage, который в mainline-сессии (unlocked
boot / unsigned image) недоступен. AP-сторона исчерпана; остаётся
userspace-матчер по кадрам TA (без TA-шаблонов).

## 2026-12-06 (проверка загрузки TA): mdt_len не помогает

Вендорский qseecom передаёт в TZ `mdt_len` = размер `.mdt` и склеивает
образ как `mdt + b00..bNN`. Проверены три варианта APP_START:

| образ | mdt_len | результат |
|---|---|---|
| `mdt + b00..bNN` (append) | 7260 | `-22` (TZ EINVAL) |
| плоский по `p_offset` + полный mdt | 7260 | `-22` |
| плоский по `p_offset` | 0 | **status=0** (TA грузится) |

То есть эта TZ принимает sileadta только с `mdt_len=0`; вендорский путь
с `mdt_len` здесь не работает (вероятно, образ/манифест другой версии).
`mdt_len` в `qcom_scm_qseecom_app_load()` оставлен параметром, но шим
передаёт 0. INIT2 после этого по-прежнему `0x00200038` (storage off).

Порт TEE-storage закрыт: AP-протокола нет, ключ keymaster доставлен,
параметры загрузки TA перебраны. Остаётся только userspace-матчер.

## 2026-12-06 (userspace matcher, финал)

Так как TEE-storage недоступен, начат userspace-путь: кадры 64×64
снимаются через sileadta, сравнение — на AP.

- `tools/hal-port/sileadrun.cpp` — порт Android-PoC в chroot:
  memfd вместо ION, `QSEECom_send_modified_cmd` вместо вендорского
  SEND_MODFD ioctl, сдвиг argv для `linker64`, ожидание по уровню
  `SIFP_IOC_IRQ_STATUS`.
- `tools/hal-port/fp-match.py` — NCC-матчер (±8 px, пропуск строки 0):
  `compare`, `enroll`, `verify`.
- Проверено: кадры **живые** (сумма/дисперсия меняются между захватами),
  NCC одного и того же пальца ~0.95.  Но текущий dump (`0x52` a3=0)
  отдаёт **статичную тестовую картинку** (разница между «разными
  пальцами» ≤2 отсчёта, NCC тоже ~0.95).  `0x23 CAPTURE_IMG_RAW`
  возвращает `-1001`, `0x02` — `-1018`/`-1026`.
- Реальный кадр снимает HAL (`0x02` rsp=0 в auth-цикле), но
  `silfp_finger_set_dump_path` не создаёт файлов.  Следующий шаг —
  разобрать `silfp_bmp_get_img/save` (или правильные аргументы
  `0x52/0x23`), чтобы получить live-кадр, после чего порог матчера
  калибруется по «свой/чужой».

## 2026-12-08 (ветка приостановлена)

Работа по отпечатку **поставлена на паузу** до финализации рабочего
образа: на устройстве проверено, что TA-storage не включается ни одним
AP-протоколом (`0x1c` — no-op, `0x09` — `-1016`, `AUTH_STEP` — `-1023`),
а живой auth-кадр HAL наружу не отдаёт (`0x52` — статичная тест-картинка,
`0x23` — `-1001`, notify-дампы пустые). Экспериментальные драйверы и
hal-port остаются в дереве, но в релизный образ ничего не добавлено и
загрузку они не меняют. Продолжение — с реверса `silfp_impl_capture_image`
и TA-команд `0x02/0x52/0x23` (эталонный auth-трейс на Android снимается
через `tools/hal-port/qseecom_trace.c`).

## 2026-12-09: live auth frame — найден

Ключом оказался не новый TA-протокол, а вендорский debug-dump HAL:

- `silfp_impl_set_capture_dump_flag(4)` ставит флаг `[libsl_fp_impl+0x78c]`;
- после захвата (auth step / capture) HAL вызывает
  `silfp_ext_skt_capture_dump()` и заполняет глобалы изображения
  `+0x64758` (ptr), `+0x64760` (bits), `+0x64768/6c` (w/h);
- `tools/hal-port/authcall.c` теперь вызывает этот флаг до auth и читает
  кадр через `/proc/self/mem` (с маской TBI top-byte, иначе `pread` = EIO).

Проверено на живом пальце: кадр **64x64, 8 бит**, диапазон 79..255,
выраженная гребневая структура. Матчер `fp-match.py` (high-pass + поиск
сдвига ±20 px и поворота ±20°) даёт:

| пара | NCC |
|---|---|
| один палец (два тапа, t1/t2) | 0.61 |
| тот же палец, другая сессия | 0.65–0.77 |
| разные пальцы | 0.13–0.16 |

TA-storage при этом по-прежнему недоступен (`AUTH_STEP -1023`), но для
userspace-матчинга это больше не нужно: кадр снимается, сравнение
работает на AP. Процедура сборки/запуска — в
`tools/hal-port/README.md` (раздел 2026-12-09).
