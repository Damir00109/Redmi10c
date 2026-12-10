# Отпечаток (Silead) на Redmi 10C — разбор и план для mainline

Дата: 2026-12-02. Устройство: `fog`/`rain`, SM6225. Сенсор: **Silead**
(не FPC, хотя в прошивке лежат TA `fpctzapp` и `goodixfp` для других вариантов).

## Железо и DT (сток)

Узел в вендорском DT (`khaje-idp.dtsi`):

```
silead_fp {
    compatible = "sil,silead_fp";
    qcom,qup-id = <6>;              /* SPI QUP6 */
    spi-max-frequency = <0x493e00>; /* 4.8 MHz */
    interrupts = <0x53 0x2008>;     /* gpio83, IRQ_TYPE_EDGE_RISING|? */
    avdd-gpios  = <&tlmm 100 1>;    /* питание */
    rst-gpios   = <&tlmm 104 0>;    /* reset */
    irq-gpios   = <&tlmm 83 8200>;  /* IRQ */
    avdd-supply = <&pm6125_l9>;
    vddio-supply= <&pm6125_l9>;
};
```

Тайлы TLMM: gpio83 — WEST, gpio100/104 — SOUTH. В mainline эти пины уже сняты
с `reserved_gpios` (см. `docs/GPIO-PIN-MAP.md`).

## Kernel-драйвер Silead (сток)

`drivers/input/fingerprint/silead/` (`silead_fp.c`, `silead_fp_qcom.c`):

- **не общается с TrustZone** — только питание, reset, SPI, IRQ;
- создаёт `/dev/silead_fp` (class `silead_fp`) и `input`-устройство для NAV;
- ioctl: init/deinit, reset, enable/disable/clear IRQ, ACQ/RLS SPI, wait IRQ
  (используется HAL и PoC);
- SPI-передачи идут из userspace через ioctl/read/write;
- IRQ gpio83 будит userspace (палец).

## TrustZone

| Слой | Компонент |
|---|---|
| TA (secure world) | **`sileadta`** (`/image/sileadta.mdt` + `.b00…b07` в разделе `modem_a`) |
| Загрузчик TA | Android `QSEECom` (QSEE OS SCM calls) |
| HAL | `fingerprint.silead.default.so` → `libsl_fp_impl.so` |
| Keymaster | TA `keymaster64` (blob для `SET_KEY_DATA`) |

HAL:
1. открывает `/dev/silead_fp`, включает питание/SPI/reset;
2. `dlopen(libQSEEComAPI.so)`, `QSEECom_start_app(path, "sileadta", 0x400)`;
3. `QSEECom_send_cmd` / `send_modified_cmd` с dma-buf (ION) для данных;
4. регистрирует listener (TA может просить SPI), получает события NAV;
5. матчинг и шаблоны — **внутри TA**, AP видит результат.

## PoC (silead-snap) — что уже доказано

`/mnt/128/silead-snap.tar.gz` (автор — пользователь): Android-root клиент,
который грузит `sileadta` и снимает реальный кадр 64×64.

Ключевое из `native-lib.cpp`:

- QSEECom: `start_app(path, name, 0x400)`, `send_cmd(h, req, 64, rsp, 64)`,
  `send_modified_cmd(h, req, 64, rsp, 64, ion_fd_info)`;
- normal cmd: `req[0]=cmd`, args `req[16..28]`;
- modified cmd: `req[0]=cmd`, `req[4]=u64 phys of data buffer`,
  args `req[12..24]`; kernel подставляет phys по `cmd_buf_offset=4`;
- data buffer 0x10000 (dma_heap/ION), кадр 4096 B (64×64, 8 бит).

Команды (из PoC):

| cmd | Назначение |
|---|---|
| `0x59` | config/reg read/write (init op, 0x1003/0x8004/0x1004/0x1013) |
| `0x1f` | SET_LOG_MODE |
| `0x20` | SET_SPI_DEV |
| `0x0e` | INIT (0x80064, 0x493e00, 0x64000) |
| `0x1b` | INIT2 |
| `0x30` | SET_KEY_DATA (keymaster blob) |
| `0x50` | GET_VERSIONS |
| `0x39` | GET_OTP |
| `0x0d` | NAV_SUPPORT |
| `0x01` | mode switch (1=auth, 2=nav, 3=download) |
| `0x0a` | NAV_START |
| `0x03` / `0x0b` | NAV poll (event=8 — палец) |
| `0x02` / `0x05` | capture / step (auth) |
| `0x52` | TEST_IMAGE_CAPTURE (в data buffer) |
| `0x23` | CAPTURE_IMG_RAW |
| `0x56` | TEST_GET_IMG_INFO |
| `0x60` | CHECK_BROKEN |
| `0x06` | AUTH_END |
| `0x205` | keymaster64: получить blob |

PoC **не делает enroll/verify** — это test-capture; кадры вытаскиваются в
userspace. Для «правильного» варианта нужны production auth-команды TA
(вероятно, те же `0x01 mode 1` + `0x02/0x05/0x06` с шаблонами).

## План для mainline

### 1. Kernel: SPI + power (просто)

Порт `silead_fp` под mainline: SPI QUP6, reset gpio104, IRQ gpio83,
avdd gpio100 + `pm6125_l9`, `/dev/silead_fp` ioctl API. Можно взять
вендорский драйвер и почистить.

### 2. Kernel: QSEECom userspace interface

В mainline уже есть:

- `qcom_scm_qseecom_app_load(img, len, &app_id)` — загрузить TA;
- `qcom_scm_qseecom_app_send(app_id, req, req_size, rsp, rsp_size)` — обмен;
- `qcom_tzmem` — TZ-память, физические адреса.

Нужен небольшой char-dev (misc), который:

- `LOAD`: собирает `sileadta.mdt`+`.b00…b07` в образ по ELF-сегментам,
  вызывает `app_load`, хранит `app_id`;
- `SEND`: копирует req/rsp в TZ-память, вызывает `app_send`;
- `SEND_MOD`: дополнительно принимает dma-buf fd + offset, кладёт его phys
  в `req[4]` (аналог Android `cmd_buf_offset`);
- опционально `mmap` TZ-буфера, чтобы клиент не копировал 64 КБ.

Android-слой (`libQSEEComAPI`) не нужен — его заменяет этот ioctl.

### 3. Userspace: порт PoC

`native-lib.cpp` переносится на glibc:

- убрать bionic/`__android_log_print`, `system("kill ...")`;
- заменить `libQSEEComAPI` на ioctl нового char-dev;
- оставить команды/последовательности как есть;
- питание/SPI — через `/dev/silead_fp`.

Сначала цель — **init + NAV + test capture** (доказать, что TA живёт в mainline).
Затем — production auth (enroll/verify) и шаблоны.

### 4. «Без вытаскивания биометрии»

- шаблоны и матчинг остаются в TA;
- Linux получает только `match/no-match` (и, при желании, score);
- сырые кадры не сохранять; буферы — TZ/dma, обнулять после отправки;
- для логина — свой PAM-модуль/демон (fprintd/libfprint не умеют «TA сам матчит»).

## Что нужно снять с Android

`tools/fp-dump-android.sh` — собирает dmesg, `/proc/interrupts`, sysfs
`silead_fp`, pinctrl (gpio83/100/104), regulators L9, clocks QUP, SELinux.
Запуск: Android + Magisk root + adb.

Дополнительно (когда будет палец): `snap.sh` из PoC — лог init/версий/OTP и
кадр; по логу видно TA-версию и поведение NAV.

## Открытые вопросы

1. Production auth-команды TA (enroll/verify) и формат шаблонов — нужен
   QSEECom-трейс вендорского HAL (`qsee-trace.log`/`docs/FINGERPRINT.md` из
   PoC-проекта) или дизасм `libsl_fp_impl.so`.
2. keymaster64: заработает ли `0x205` blob в mainline (TA `keymaster64` надо
   тоже загрузить; ключи могут быть завязаны на Android attestation).
3. Нужен ли QSEECom listener (PoC обходится polling'ом NAV — хороший знак).

## Снято с Android (2026-12-02)

Устройство в LineageOS 24 (Android 17), Magisk root, `adb`:

| Параметр | Значение |
|---|---|
| QSEECOM | `qsee_version = 0x1402000`, `/dev/qseecom` 235:0 |
| TA | `fpctzapp` загружен (id 4) и выгружен; **`sileadta` id 5 загружен** |
| SPI | `spi_geni 4a80000.spi` (QUP6), IRQ `msmgpio 83 Edge silfp` |
| Драйвер | `/dev/silead_fp` 508:0 (0777), `platform/0.silead_fp` |
| keymaster | `0x205` blob: status `0xFF0000FF`, size 0 — **не получен** |
| Chip ID | `0x6135a080` |
| GET_VERSIONS `0x50` | `0x000f4638 0x000001ff` |
| GET_OTP `0x39` | `0x789870a5 0x00240000 ... 0x00000004` |
| IMG info `0x56` | `0x40 x 0x40`, `0x11001000` (64×64, 8 бит) |

PoC `libsileadrun.so` на этом Android:
- `start_app sileadta via /vendor/firmware_mnt/image` OK, `app_id=0` (get_app_info не заполнил);
- init/capture прошли, кадр 4096 Б записан (max 110, 1026 ненулевых байт;
  верхние строки с рисунком, остальное тёмное — палец приложен не в момент
  захвата/сдвинут);
- `SET_KEY_DATA` (`0x30`) вернул `0xfffffc0b` — keymaster blob не получен;
  для шаблонов/шифрования это отдельная задача.

Вывод: **TA грузится и test-capture работает**, keymaster-путь пока нет.

## Mainline: TA загружена и сенсор инициализируется (2026-12-02)

Собраны `drivers/misc/qseecom_fp.c` и `drivers/misc/silead_fp.c`
(`CONFIG_QSEECOM_FP=y`, `CONFIG_SILEAD_FP=y`), устройства
`/dev/qseecom-fp` и `/dev/silead_fp`.

Проверено на Linux 7.3 (`tools/ta-load`):

| Шаг | Результат |
|---|---|
| `APP_START sileadta` | OK, `app_id=3` (потом 5/8 при перезагрузках) |
| `silead_fp INIT` | `dev_id=6 speed=4800000 ta=sileadta` |
| Chip ID (`0x0e`) | `0x6135a080` — как в Android |
| GET_OTP `0x39` | `0x789870a5 0x00240000 … 0x04` |
| GET_VERSIONS `0x50` | `0x000f4638 0x000001ff` |
| keymaster64 `0x205` | **blob получен**: status 0, offset 12, size 152 |
| WAIT_IRQ gpio83 | `ret=0 seen=1` — **аппаратный IRQ работает** |
| `0x52` frameprobe | кадр 4096 Б читается (без пальца — мусор) |
| auth dance | после `0x01(0)`/`0x38` — **ESD latch `-1035`**; avdd power-cycle не снимает |

То есть mainline прошёл дальше PoC: TA, SPI-инициализация, OTP, keymaster и
IRQ уже работают. Остался ESD-статус на auth-последовательности — следующий
шаг: сравнить порядок reset/power с `native-lib.cpp` (`once`) и вендорским
HAL (возможно, нужен `SIFP_IOC_RESET` непосредственно перед arm, другой
порядок `0x01(0)/0x38`, или удержание reset дольше).

### auth-попытки на mainline (2026-12-02, продолжение)

`authwait`/`authsnap`/`authirq` доходят до IRQ и mode dance, но:

- `0x38` после INIT и после MODE 3/0 возвращает `-1035` — **это не блокер**:
  после MODE 3/1 он снова `4` (успех). `esd_recover` в `authirq` только
  мешает (делает лишний power-cycle).
- `0x02 CAPTURE` стабильно `-1026` (SPI timeout), `0x05 AUTH_STEP` `-1023`
  (mistouch), `0x52` отдаёт одинаковый пустой кадр.

Вероятные причины: IRQ `seen=1` срабатывает сразу при arm (ложный фронт/
stale completion), палец в момент `0x02` уже не на сенсоре; либо нужен
`0x04`/`0x0c` после IRQ (как в vendor HAL) до mode dance. Следующий шаг —
убрать `esd_recover`, добавить `0x04` после IRQ и проверить capture при
пальце, удерживаемом с момента до arm.

### Разбор логов auth (2026-12-02)

- После `fp_clr_irq()` ложный фронт от reset остался: completion взводился
  фронтом reset уже **после** очистки. Исправлено: IRQ **выключается на время
  reset** (`SIFP_IOC_DISABLE_IRQ`), включается после arm (`0x01(2)`) и сразу
  очищается. Проверено: `WAIT_IRQ` теперь блокируется и ждёт реального
  касания, а не возвращает `seen=1` мгновенно.
- `0x38` после INIT/MODE3/0 = `-1035` — нормальный промежуточный статус;
  после MODE3/1 часто `4`. `esd_recover` в `authirq` только мешает.
- `0x36/0x37` калибровка даёт `-1013/-1005` и у вендора — не блокер.
- `0x02` без реального касания: `-1026 SPI_TIMEOUT`, `0x52` — одинаковый
  пустой кадр. С реальным пальцем предыдущие прогоны давали `CAPTURE=0` и
  кадр, меняющийся при касании.
- `AUTH_STEP -1023` = `QUALITY_COVERAREA_FAILED`: кадр снят, но площади
  отпечатка не хватает для решения. Вендор в этом случае не ретраит кадр, а
  ждёт **свежий фронт** (lift + re-press) и повторяет цикл.
- Для verify нужны шаблоны `.dat` (`fff0cad64`, `f7f0961aa`) и `silead.tpl`;
  в текущем `/lib/firmware/fp` их нет (authsnap ищет `/tmp/...`). Без них
  `AUTH_STEP` всегда mistouch.

### Android-артефакты (2026-12-02, вытащено из /data)

- `/data/vendor_de/0/fpdata/silead.tpl` — 980 Б: 16-байтный заголовок
  (`3f f0 e0 0a 72 1f bd f4 …`) и **нули** — база шаблонов пустая.
- `/data/vendor_de/0/fpdata/silead.bak` — 980 Б, то же самое.
- `/data/vendor/silead/config/6135a080-6135a080-00000000.cfg` — 19 993 Б,
  калибровочный конфиг сенсора (тот же размер, что `silead.cfg` из
  `docs/fingerprint/stock/`).
- Файлов `fff0cad64.dat` / `f7f0961aa.dat` в `/data` **нет** — старые
  шаблоны утеряны/удалены после загрузки в TA.

Следствие: **verify сейчас невозможен** — в TA нет базы шаблонов. Чтобы
проверить auth, нужно либо заенроллить палец на Android и перехватить `.dat`
до удаления (QSEECom-шим уже есть в ветке `origin/nfc`), либо реализовать
`ENROLL_START/STEP/END` в mainline-клиенте.

## 2026-12-05: карта TA-команд (`scanid`) и путь к enroll

`ta-load /lib/firmware/fp sileadta scanid` (после полного init) даёт
следующую карту. Статус — `rx[4]`; `0` = успех, `-1012` = нужен
data/аргумент, `-1015` = нет такой команды/режима, `-1023` =
`QUALITY_COVERAREA_FAILED`, `4` = `CHECK_ESD` OK.

| cmd | имя (TA strings) | scanid |
|---|---|---|
| `0x00` | — | -1015 |
| `0x01` | MODE | 0 |
| `0x02` | CAPTURE_IMG | -1018 (без пальца) |
| `0x03` | NAV_STEP | 0 |
| `0x04` | NAV_END | 0 |
| `0x05` | AUTH_STEP | -1023 (нет шаблона/кадра) |
| `0x06` | AUTH_END | 0 |
| `0x07` | **ENROLL_START** | **0** |
| `0x08` | **ENROLL_STEP** | -1021, `rx[0]=0x0c` |
| `0x09` | **ENROLL_END** | -1016 |
| `0x0a` | NAV_START | 0 |
| `0x0b` | NAV_CAPTURE_IMG | -1019 |
| `0x0c` | NAV_END | 0 |
| `0x0d` | NAV_SUPPORT | 0 (`rx[0]=2`) |
| `0x10` | SET_GID | 0 (`rx[0]=2`) |
| `0x11` | LOAD_USER_DB | -1012 (нужен path) |
| `0x12` | LOAD_ENROLL_CHALLENGE? | -1016 |
| `0x13` | SET_ENROLL_CHALLENGE? | 0 |
| `0x14` | VERIFY_ENROLL_CHALLENGE? | -1012 |
| `0x15/0x16` | challenge/auth-id | 0, два 32-бит значения |
| `0x18` | LOAD_AUTH_ID | 0 (`0x3bf46d01 0x980c5fc3`) |
| `0x19` | GET_AUTH_OBJ | -1012 (нужны args) |
| `0x1c` | LOAD_TEMPLATE | -1012 (нужен blob) |
| `0x1d` | SAVE_TEMPLATE | -1012 |
| `0x1e` | UPDATE_TEMPLATE | -1012 |
| `0x1f` | SET_LOG_MODE | 0 |
| `0x20` | SET_SPI_DEV | dev 6/14 |
| `0x21` | — | 0 |
| `0x22..0x2f` | NAV/CAPTURE варианты | -1001/-1015 (нужны args) |
| `0x30` | SET_KEY_DATA | -1013 (без blob) |
| `0x36/0x37` | calibration | -1012 / 0 |
| `0x38` | CHECK_ESD | 4 (OK) |
| `0x39` | GET_OTP | (skipped) |
| `0x50` | GET_VERSIONS | (skipped) |
| `0x52` | TEST_IMAGE_CAPTURE | -1012 |
| `0x54` | TEST_IMAGE_FINISH | 0 |
| `0x56` | TEST_GET_IMG_INFO | 0 (`0x40×0x40`, `0x11001000`) |
| `0x60` | CHECK_BROKEN | 0 |

Вывод: **enroll-команды — 0x07/0x08/0x09**; шаблон сохраняется
`0x1d`/`0x1e`, читается `0x1c`; БД — `0x10/0x11/0x13/0x18/0x19`.

### Два пути к рабочему отпечатку

1. **Быстрый (verify без reverse-enroll):** загрузиться в Android,
   заенроллить палец в настройках (HAL сам сохранит шаблоны), скопировать
   `/data/vendor_de/0/fpdata/silead.tpl` + `f*.dat` (или
   `/data/silead/fp/`) в Ubuntu `/lib/firmware/fp/`, затем в mainline
   прогнать `authsnap`/`authirq`. Это проверяет весь mainline auth-путь
   на реальном шаблоне и не требует разбора enroll-протокола.
2. **Полный mainline enroll:** реализовать в `ta-load.c` режим
   `enroll` (0x07 → NAV arm → 0x02 capture → 0x08 step → 0x09 end →
   0x1d save), снять шаблон в `/lib/firmware/fp/` и проверить auth.
   Нужен палец на ~8–10 захватов; аргументы 0x08 подбираются по
   статусам (`-1021`, `rx[0]=0x0c`).

Шаблоны в Android сейчас пустые (`silead.tpl` — 16-байтный заголовок и
нули), поэтому verify в mainline без enroll невозможен.

## 2026-12-05: TA-бинарь и enroll-probe

`sileadta` — **ELF32 ARM** (не AArch64), 8 сегментов; код лежит в
`sileadta.b02` (VA 0, 0x1252bc), данные — `.b04` (VA 0x127000) и
`.b07` (VA 0x181000). Таблица имён команд найдена в `.b04` по адресу
`0x12753c`: массив 32-битных указателей на строки в `.b02`
(`CAPTURE_IMG`, `AUTH_START`, `ENROLL_START`, …). Это удобная точка для
статического разбора диспетчера.

Новый режим `ta-load ... enrollprobe` (в `tools/ta-load.c`) делает
полный init, затем пробует enroll-команды. Результат на устройстве:

| Команда | Аргументы | Статус | Вывод |
|---|---|---|---|
| `0x07` | 0 | 0 | `rx0=2` |
| `0x07` | 1/2/3 | 0 | `rx0=0` |
| `0x09` после `0x07` | — | **-1016** | enroll-сессия не завершена |
| `0x08` (dummy 256 B) | 0..3 | **-1024** | `rx0=0x0c` — нужен реальный capture |
| `0x1d` (dummy 4K) | — | -1012 | нет валидного шаблона |
| `0x1c` | — | -1012 | нет валидного шаблона |
| `0x12` | — | -1016 | challenge/session отсутствует |
| `0x14` | — | -1012 | нужен аргумент/данные |

То есть `0x07` стартует enroll, `0x08` — шаг, который требует
**реальный кадр** (`0x02`), `0x09` закрывает сессию; без пальца
`0x08`/`0x09` не проходят. Дальше без пальца можно:

1. Разобрать TA-диспетчер: найти switch по wire-ID и таблицу
   обработчиков, вытащить точные аргументы `0x08` (размер/qualiry) и
   `0x1d` (формат шаблона).
2. Дизассемблировать `libsl_fp_impl.so`: `silfp_cmd_*` — обёртки над
   таблицей `[0x640e8]`; найти инициализацию таблицы (HAL/`silfp_dev_init`)
   и реальные обработчики.
3. Снять trace вендорского HAL на Android (root) при enroll — самый
   быстрый способ увидеть все аргументы; палец нужен только Android.

Пути шаблонов/конфигов из строк `libsl_fp_impl`:
`/data/silead/fp/silead.tpl`, `/data/silead/fp/f%d.dat`,
`/data/vendor/silead/config/%08x-%08x-%08x.cfg`,
`/vendor/etc/silead/sysparms`.

### 2026-12-05: high-level enroll flow из `libsl_fp_impl.so`

Дизассемблер `silfp_enroll_command` (0x33b1c) показывает вендорскую
последовательность:

1. `silfp_impl_get_enroll_num(&n)` — сколько ещё осталось.
2. `silfp_impl_enroll_start()` — **без аргументов** (wire `0x07`).
3. Цикл:
   - `silfp_impl_capture_image(1, 0)` — захват (wire `0x02`, args 1,0);
   - `silfp_impl_is_finger_down()`;
   - `silfp_impl_enroll_step(&result)` — указатель на **4-байтовый
     result**, не на кадр; кадр уже лежит в общем буфере после `0x02`;
   - если `result == 0`, цикл завершён.
4. `silfp_impl_enroll_end(&template)` — конец + `silfp_cmd_save_template`
   + `silfp_storage_save` (wire `0x09`, затем `0x1d`/`0x1e`).

Отсюда понятно, почему наш `enrollprobe` с dummy-буфером даёт
`0x08 -> -1024` (`rx0=0x0c`) и `0x09 -> -1016`: нет реального кадра,
`result` не заполнен, сохранять нечего.

Следующий шаг без пальца — найти низкоуровневый обработчик
`silfp_cmd_enroll_step`/таблицу `[0x640e8]` и точный формат
`&result`/`&template`; функциональный тест всё равно потребует палец.

### 2026-12-05: живой кадр есть, enroll-step ждёт ту же сессию

`authsnap` с реальным пальцем снял валидный кадр: после 3-й попытки
`0x52` отдал 4096 Б, `sum≈0x9b000`, `var≈0x21xxxx`
(`/tmp/silead-auth-frame.raw`). То есть **сенсор и захват работают**;
`0x02` при этом отвечает `-1018` (качество/подвижность), а не `-1026`
(SPI timeout).

Проверка `0x08` на сохранённом кадре (`stepfile`, без `0x02` в этой
сессии) — **-1024**, `result=0x0c`, даже с 4-байтовым буфером. То есть
`ENROLL_STEP` не принимает кадр, подсунутый с хоста: ему нужен **живой
`0x02`-захват в той же TA-сессии**. Сохранённый кадр полезен для
отладки, но не заменяет `0x02`.

Следующий (и последний) тест — один живой прогон `enroll`:
`0x07` → IRQ → `0x02(0,0/1)` (как в `authsnap`) → `0x05` → при
`cap=-1018` сразу `0x08` с 4-байтовым result-буфером. Если `0x08`
вернёт 0 — `0x09`/`0x1c` и шаблон; если снова -1024 — нужен
`0x08`-handler из TA/`libsl_fp_impl` (аргументы/буфер) или trace
вендорского HAL.

### 2026-12-05: последний live-прогон и окно удержания

Прогон `enroll` с IRQ: `WAIT_IRQ seen=1` (касание поймано), но все
`0x02(0,0/1)` вернули `-1026` (SPI timeout) — палец не удержан в момент
захвата. На валидном live-кадре `0x08` в этой серии не проверялся.

Инструмент обновлён: 30 раундов (~20 с) после IRQ, последовательность
`0x02(0,0/1)` → `0x05` → `0x52` (кадр) → `0x08` (4-байтовый result,
fallback — сам кадр). Когда будет палец — один прогон, держать 20 с.

### 2026-12-05: tap-режим — enroll-step принят

Важное уточнение: при **tap** (прикладывать/убирать) `0x02` стабильно
даёт `capture=0`, а `0x08` отвечает **`step=100`, `result=0`** — это
**успех/принятый шаг**, а не ошибка. В прошлом прогоне инструмент
считал успехом только `status==0`, поэтому игнорировал `100`.

Текущее состояние `tools/ta-load.c`:
- `0x02(0,0/1)` → `0x05` → `0x52` → `0x08` (4-байтовый result);
- `step>0 && result==0` считается принятым шагом;
- счётчик `good`, цель **12** (из `0x08`-ошибки `result=0x0c` и
  `enroll_post_num`); после 12 — `0x1d` save template (980 Б);
- tap-режим: 30 раундов после IRQ, палец прикладывать/убирать.

Следующий тест: тапать до 12 принятых шагов; инструмент сохранит
`/tmp/silead-enroll.tpl` (980 Б), затем проверить auth с этим шаблоном.

### 2026-12-05: одного принятого шага достаточно

Дизассемблер `silfp_enroll_command` (0x33d18–0x33f10) уточняет цикл:

- `silfp_impl_enroll_step(&result)` возвращает `w0`; при `w0 < 0` — ошибка;
- если `result == 0` → ветка 33eb0 → при `w0 >= 0` и `result == 0` →
  **33f04 → `silfp_impl_enroll_end`**. То есть **один** принятый шаг
  (`step=100`, `result=0`) завершает enroll, а не 12.
- `result=0x0c` в неудачном шаге — код ошибки/остаток, не цель.
- `silfp_impl_enroll_end` вызывает **сначала `0x1d SAVE_TEMPLATE`
  (980 Б), затем `0x09 ENROLL_END`**; порядок в `ta-load` исправлен.
- `enroll_post_num`/`enroll_loop` относятся к пост-обработке, не к
  числу захватов.

Итог: в tap-прогоне `step=100/result=0` уже был успехом; нужно было
сразу сохранить шаблон. Следующий tap-тест: первый же принятый шаг →
`0x1d` → `/tmp/silead-enroll.tpl` → auth.

### 2026-12-05: `enroll_end` = SAVE_TEMPLATE(980) → ENROLL_END

`silfp_impl_enroll_end` (0x3b774) делает:

1. `w21 = imax_template_size` (глобал; Android `silead.tpl` = 980 Б);
2. `malloc(w21)`, `memset(0)`;
3. `silfp_cmd_save_template(buffer, &len)` → wire `0x1d`, data — шаблон;
4. `silfp_storage_save(buffer, len, name, path)` — запись в БД;
5. `silfp_cmd_enroll_end(result, ctx)` → wire `0x09`, `a0` = 0/-1.

Значит, после **одного** `0x08 step=100/result=0` нужно сразу:
`0x1d` (data 980, `a1=980`) → сохранить буфер → `0x09`.
`ta-load` уже делает это в таком порядке; шаблон пишется в
`/tmp/silead-enroll.tpl`.

### 2026-12-05 (продолжение): шаблон не грузится — storage-плагин TA

Живые тесты с Android-шаблоном и правильным пальцем дают стабильно
`AUTH_STEP -1023`. Причина — **не** палец и не `sec_id`:

- `silead.tpl` — массив записей по 96 Б: `+0x08 u32 id`,
  `+0x0c u32 size`, `+0x10 name[32]`, **`+0x58 u64 sec_id`**. Загрузчик
  теперь берёт `sec_id` оттуда и кладёт id шаблона в `req[16]`.
- `0x1b INIT2` — modified-команда со строкой **`"silead@fp"`**.
- `0x1d SAVE_TEMPLATE` принимает ёмкость в `req[12]`, размер ответа —
  в `rsp[0]`.
- Но TA возвращает `fp_storage_normal_style() == 0` (флаги init2
  `0x00200038`, бит 0 = 0), поэтому `0x1c` — **молчаливый no-op**,
  а `0x1d` — `-1032`. Нужен vendor REE/storage слой.

Полный разбор и план port'а vendor HAL: `docs/FINGERPRINT-STORAGE-PORT.md`.

### 2026-12-10: база v7.3.8 и живые проверки питания/SPI

Ветка `feature/fingerprint` переведена на Linux 7.3.8 (`kernel.patch`
перегенерирован, конфликт только `ufs-qcom`). Собран и загружен
fp-образ; проверено на телефоне:

- TA `sileadta` загружается, `silead_fp INIT ret=0`,
  `dev_id=6`, 4.8 МГц, `dev=silead_spi`.
- `0x0e INIT(0x80064,0x493e00,0x64000,0)` → **chip id `0x6135a080`**
  (SPI реально работает).
- `0x1b INIT2("silead@fp")` → **status 0**, flags `0x00200038`
  (bit0=0 — storage-стиль заглушки подтверждён).
- `0x39 GET_OTP` → данные; `0x38 CHECK_ESD` → **4**; `0x56` img info
  64×64; `0x52 TEST_IMAGE_CAPTURE` (send_mod4, 0x1000, mode 3) →
  **status 0, 4096 байт** (кадр нулевой) — bulk-read в TEE работает.
- `0x1c LOAD_TEMPLATE` с dummy → **0** (no-op); `0x1d SAVE_TEMPLATE`
  → **-1032**, size 0. Статический вывод о storage-заглушке
  подтверждён живьём.
- `0x02`/`0x03` без пальца → `-1026` (нет кадра, 505 мс); с пальцем
  не проверялось (сессия пользователя).
- IRQ `msmgpio 83 Edge silead_fp`; gpio100/104 `out high`,
  gpio83 `in high`; `pm6125_l9` 1.8 В с потребителями
  `silead_fp-vddio/-avdd`.

`tools/ta-load.c` дополнен: `test` теперь использует
`capture_test_frame()` (был -1012), `enroll` после `0x09` сразу
делает `0x04→0x02→0x05→0x06` в том же инстансе TA (session-only),
добавлены `tpltest` и `cfgextern`.

### 2026-12-10 (продолжение): UPDATE_CFG — исправлен пакет

Ранний `cfgextern` собирал PACKAGE с `total_len = 24`, но передавал в
`req[12]` и shared-буфер **64** байта. `silfp_cfg_chip_upd_parse()`
требует `total_len == len`, иначе молча отбрасывает пакет, а
`fp_impl_update_cfg` всё равно возвращает 0 — поэтому «status 0» ничего
не доказывал, поле `use_extern_template_buf` не применялось.

Исправлено в `tools/ta-load.c`:

- `cfgextern <field> <val>` — ровно 24 байта (`total_len = len`);
  по умолчанию поле `0x6400000E` (+0x1b4, `use_extern_template_buf`).
- `cfgfull` — пакет из трёх записей (56 байт): пороги `0x64000006`/
  `0x64000007` = 0 и `0x6400000E` = 1.
- После `0x1a` идёт **проба эффекта**: `0x1c` с dummy 4 Б без
  `AUTH_START`. Если extern-бит реально встал, `LOAD_TEMPLATE` идёт в
  `silfp_algo_auth_add_tpl()` и вернёт ошибку (-1007/-1034); если
  TA по-прежнему в ветке «return 0» — пакет не применился.
