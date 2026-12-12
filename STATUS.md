# Статус bring-up

Обновлено: **2026-12-12**  
Устройство: **Xiaomi Redmi 10C `rain`/`fog`** (SM6225 «Khaje», вариант 3/64).  
Linux: **7.3.8** + `kernel.patch`; rootfs: **Ubuntu 26.04.1** на разделе `cust`
(слот `b`), Android сохранён на слоте `a`. Загрузка — прошивка `boot_b` +
`set_active b` (на этом ABL `fastboot boot` отдаёт `Load Error`).
Полная матрица по компонентам: [`docs/HARDWARE-MATRIX-2026-12-01.md`](docs/HARDWARE-MATRIX-2026-12-01.md).
Автопроверка железа: `tools/hw-matrix.sh`.

## 2026-12-12: baseline, VCM закрыт софтово

- `tools/hw-matrix.sh`: **34 OK, 0 FAIL, 1 skip** (SIM отсутствует);
  baseline [`docs/baseline-2026-12-12.txt`](docs/baseline-2026-12-12.txt)
  (+ `-dmesg.txt`), 0 WARNING/BUG/Oops.
- `tools/check-style.sh`: **0 errors, 2 warnings, 370 checks**.
- VCM GT9764: извлечена **применённая** запись живого `dtbo_a`
  (`ro.boot.dtbo_idx=58`, всего 61 запись) — совпала с прежним разбором.
  С реально открытой камерой вендор забирает **gpio102**
  (`qcom,actuator0`, pinctrl active-high) — `CAM_VAF0` подтверждён
  (прежнее «unclaimed» было снято при закрытой камере).
- В fp-DTB убран `always-on` у `cam_vaf`: VDD (gpio102) теперь поднимается
  **после** VDDIO на старте сессии (`s5kjn1` → `afvdd`). Проверено:
  gpio102 low в буте, high в стриме. VCM всё равно NACK.
- Итог по VCM: софтовые версии закрыты (адрес, 8/16-бит, 100k/400k/1M,
  запись/чтение, сканы, рельсы, порядок питания) — нужен замер или
  донорский модуль. Подробно: [`docs/CAMERA.md`](docs/CAMERA.md).
- **Suspend паниковал — причина найдена и исправлена.** Это upstream-баг
  7.3.8: `rain-bt-suspend` делает unbind serdev → `qca_close()` →
  `debugfs_remove()` по уже отрицательному dentry `ibs`, потому что
  `hci_unregister_dev()` сносит `hdev->debugfs` **раньше**, чем
  `hci_uart_unregister_device()` закрывает протокол
  (`simple_recursive_removal()` → NULL `d_inode`). Фикс в
  `drivers/bluetooth/hci_qca.c`: каталог `hciN-ibs` создаётся под корнем
  debugfs, а не под `hdev->debugfs`, поэтому его время жизни принадлежит
  драйверу. Проверено на fp-ядре: unbind/bind BT без паники,
  `systemctl suspend` → `success=1 fail=0`, **тот же `boot_id`**,
  BT/сенсоры/regdom/Wi-Fi поднимаются после resume.
- Заодно cmdline `panic=0` → **`panic=10`**: паника теперь сама уходит в
  ребут, а не висит с логами на экране.
- Suspend soak: **5 циклов**, `success=5 fail=0`, `boot_id` один и тот же;
  после каждого resume BT/Wi-Fi/regdom/сенсоры поднимаются, 0 failed units.
- Камеры: AE-цикл до 4 шагов (front: mean 169→413), устойчивый gray-world
  AWB (R/G/B 138/146/144); переключение front→depth→rear без ребута
  проверено (все rc=0).
- **Найден и исправлен ещё один suspend-баг:** `rain-bt-recover.timer`
  (каждые 45 с) видел отвязанный suspend-шимом `hci0` и привязывал serdev
  обратно → `qca_suspend -110`, 2 из 21 снов срывались. Фикс: флаг
  `/run/rain-bt-suspended` (ставится **до** unbind, снимается в rebind),
  recovery его уважает. После фикса: **20/20**, `fail` не растёт.
- Ребут-стресс: 5/5 `systemctl reboot`, каждый — `running`, failed=0,
  0 WARNING/Oops; hw-matrix после — 34/0/1.
- **Стабильность:** UFS 1 ГБ запись/чтение — md5 совпал после
  `drop_caches`, 0 ошибок; память 1.5 ГБ alloc+touch — без OOM/oops;
  thermal 8×нагрузка 3 мин — failed=0; камеры 6 прогонов по 20 кадров —
  rc=0, 0 warn; Wi-Fi/BT reconnect 3/3; sysrq-паника → авто-ребут,
  pstore-лог сохранён.
- **Грабли:** cmdline из boot-образа **игнорируется** — в ядре
  `CONFIG_CMDLINE_FORCE=y`, действует встроенный `CONFIG_CMDLINE`.
  Поэтому `panic=10` добавлен в `kernel.config` (проверено:
  `/sys/module/kernel/parameters/panic = 10`).
- **Boot-шум `q6asm/q6adm -22` убран:** PulseAudio на старте пробовал
  профиль `VoiceCall` — duplex (Mic+Earpiece) на `hw:0,0`, q6asm такой
  `hw_params` отвергает (`-ENOMEM`), затем `close copp -22` /
  `stream reg failed -22` (8 строк). Профиль убран из UCM (`raincall`
  использует HiFi+Mic). Проверено: **0 ошибок**, `speaker-test` rc=0,
  PA active, `journal_err` 63 → 8.
- Запущен суточный soak (`tools/stability-soak.sh`), снимки в
  `/var/log/rain-soak.log`.

## 2026-12-11: fp-ядро v7.3.8 и повторный прогон

- `boot_b` = `rootfs/out/boot-linux-fp.img` (7.3.8 + fp-драйверы),
  `set_active b`, холодная загрузка: `running`, failed units **0**.
- `tools/hw-matrix.sh`: **34 OK, 0 FAIL, 1 skip** (SIM отсутствует).
- Камеры: rear 4080x3072, front 2592x1944, depth 1600x1200 — живые кадры.
- Аудио (TTS-слова, тихо): Speaker и Earpiece играют, Mic пишет; новых
  `q6asm/q6adm` ошибок при воспроизведении нет (только probe PA на старте).
- HAL-порт отпечатка (bionic-chroot): `init=0`, `set_active_group=0`,
  `auth=0`; снят вендорский enroll-трейс
  (`0x10/0x11/0x1c/0x36/0x15/0x37/0x24/0x07`). Живой кадр/enroll ждут
  касания.
- Без SIM ModemManager не создаёт объект (`Failed to find a net port`),
  GNSS/NMEA недоступны; проверить с SIM отдельно.
- VCM: статический разбор в `docs/CAMERA.md` (PM8008 выключен и в стоке,
  VDD — GPIO102, VDDIO — 1.8 В модуля).

## Релизная сборка 2026-12-09 (финализация)

Образ собран **с нуля** из чистого дерева (`./build.sh` → модули →
`rootfs/build-rootfs.sh` → `boot-linux.img`), прошит в `boot_b`/`cust` и
проверен холодной загрузкой:

- `systemctl is-system-running` = `running`, failed units = **0**;
- boot: **48.3 с** (kernel 10.2 + userspace 38.1), graphical.target через 33 с;
- `tools/hw-matrix.sh`: **34 OK, 0 FAIL, 1 skip** (SIM отсутствует) —
  [`docs/hw-matrix-2026-12-09.md`](docs/hw-matrix-2026-12-09.md);
- baseline: [`docs/baseline-2026-12-09.txt`](docs/baseline-2026-12-09.txt)
  (+ `-dmesg.txt`), новых warn/error относительно 2026-12-08 нет;
- suspend/resume: `success=1 fail=0`, boot_id тот же; после пробуждения
  ADB, BT (`UP RUNNING`), Wi-Fi (ping 0 %), regdom `CN` и сенсоры вернулись,
  повторный hw-matrix — снова **34/0/1**;
- root fs автоматически вырос до `cust` (**19 ГБ**, занято ~10 %);
- Bluetooth поднялся сам при cold boot (`hci0 UP RUNNING`);
- сборка релиза одной командой — `tools/build-release.sh`, чек-лист —
  [`docs/RELEASE-CHECKLIST.md`](docs/RELEASE-CHECKLIST.md).
- **код приведён к mainline-оформлению** (2026-12-09): clang-format по
  kernel-стилю, SPDX, Kconfig/DT, разобраны все checkpatch ERROR/WARNING
  (`tools/check-style.sh` → **0 errors, 2 policy warnings**); после
  переформатирования перепроверены загрузка, hw-matrix и живое чтение
  NFC-метки (`TARGETS_FOUND`). Подробно —
  [`docs/MAINLINE-STYLE.md`](docs/MAINLINE-STYLE.md).

Поймано и исправлено на живом образе (подробности — коммит `c0ac7be`):

- `rain-grow-rootfs` проверял `/dev/disk/by-partlabel/cust` слишком рано
  (udev ещё не создал симлинк) → корень оставался 1.8G/100 %, rsyslog
  забивал журнал ENOSPC. Теперь helper работает в sysinit-фазе
  (`Before=local-fs.target`), ждёт устройство и падает обратно на `/dev/sda8`.
- `hci0` при холодной загрузке был `rfkill-soft-blocked` (BlueZ
  `AutoEnable=false` + сохранённый `systemd-rfkill` state) → BT лежал.
  Добавлен `rain-bt-unblock.service` (unblock + power on раз за загрузку);
  recover-таймер по-прежнему не трогает выключенное пользователем радио.

## Свежие правки (2026-12-05)

- **RTC**: разобрано по стоку — AP не может писать time-APID из-за SPMI
  ownership (`write_ee != AP`), а не «PMIC read-only»; Android и Ubuntu
  ведут одинаковый offset. `rtc-clock` добавлен в overlay, описание —
  `docs/RTC.md`.
- **Голос**: CVD 2.3 (`qcom,cvd-v2.3`), TX topology `0x10F70`, uplink
  48 кГц/1 канал до старта voice PCM; `raincall` останавливает и
  возвращает PulseAudio; добавлен `rain-voice-topology.service`.
- **rootfs**: `raincall-monitor.service` и `rain-voice-topology.service`
  включаются при сборке, `tools/call/build.sh` вызывается из
  `build-rootfs.sh`, добавлен `rain-grow-rootfs.service` (resize2fs на
  `cust` при первом буте), исправлены placement ключей в
  `networkd-dispatcher`/`NetworkManager-dispatcher` drop-in.
- **Таймерные скрипты**: `timeout` на `mmcli`, `qmicli`, `nmcli`, чтобы
  зависший вызов не держал boot/timer job.
- **hw-matrix**: добавлены проверки voice stack (PCM `hw:0,4`, TX topology
  `0x10F70`, `voice_pcm`/`voice_uplink`, `raincall-monitor`).

## Прогон 2026-12-05 (Linux, без SIM)

- `tools/hw-matrix.sh`: **34 OK, 0 FAIL, 1 skip** (SIM в обоих слотах
  absent); таблица — [`docs/hw-matrix-2026-12-05.md`](docs/hw-matrix-2026-12-05.md).
- Boot: **43.9 с** (kernel 9.9 + userspace 34.1), graphical.target через
  28 с; failed units — 0.
- Камеры: rear 4080×3072, front 2592×1944, depth 1600×1200 — все снимают;
  AE-проба rear (mean 56 → exp 4266/gain 64) отработала.
- Аудио: `speaker-test` OK; микрофон 48 кГц — RMS 112.9, peak 1410,
  97.1 % ненулевых.
- Suspend/resume: `success=1 fail=0`, тот же boot_id; BT `UP RUNNING`,
  PA, `raincall-monitor`, сенсоры и Wi-Fi (CN, ping 0 %) вернулись.
- Voice dry-run (фейковый `active` call через подменённый `mmcli`):
  PA остановлен на время, uplink 48 кГц + `voice_pcm`, topology 69488;
  после вызова PA восстановлен, helpers погашены.
- SIM/SMS/voice live не тестировались — карты нет.
- Базлайн: [`docs/baseline-2026-12-05.txt`](docs/baseline-2026-12-05.txt)
  (+ `-dmesg.txt`).

## Свежий прогон (2026-12-02)

`tools/hw-matrix.sh` на живом устройстве: **33 OK, 0 FAIL, 0 skip** (SIM Tele2, слот 2)
(skip — SIM вынута, LTE не проверить). `systemctl is-system-running` = `running`,
failed units — 0. Базлайн: `docs/baseline-2026-12-02.txt`.

| Проверено сегодня | Результат |
|---|---|
| systemd / failed units | `running`, 0 failed |
| CPU / GPU | 8 ядер, `qcom-cpufreq-hw`; `renderD128`, devfreq 320 МГц |
| DSI / подсветка | `card0-DSI-1 connected 720x1650`; brightness write + restore |
| Тачскрин / кнопки / вибратор | `fts_ts` → `event5`; gpio-keys + PMIC PON; input node |
| Питание | charging 4278 мВ; fuel gauge 82 %, health Good |
| UFS / microSD | 53 ГиБ, `running`; карта 14 ГиБ |
| USB gadget | UDC `4e00000.usb`, ADB online |
| Wi-Fi / BT | −50 dBm; `hci0 UP RUNNING` |
| Аудио / UCM | card0 `XiaomiRedmi10C`; system PA: профили HiFi (sink), Mic (source), Earpiece; `rain-ucm` |
| Thermal / сенсоры | 6 зон, 28 °C; accel/ALS/proximity через SSC; `iio-sensor-proxy` — `HasAccelerometer=true` |
| GNSS-стек | сокет `gnss-share`; (фикса нет — нужна улица) |
| NFC | `nfc0` зарегистрирован; (метки нет — чтение не проверить) |
| Камеры | 12 video-узлов |
| RTC | `rtc0` читается (1970 — PMIC read-only, компенсирует `rtc-clock`) |
| USB-C | `port0`: device/sink (sink-only, DWC3 peripheral); зарядка + ADB |
| Suspend/resume | 2 успешных, 0 failed (с SIM); ADB/BT/PA/сенсоры/regdom и LTE-data восстанавливаются (~36 с) |

## Работает (проверено на устройстве)

| Группа | Что именно |
|---|---|
| Загрузка | Linux 7.3 со слота `b`, `fastboot boot`; Android на слоте `a` не тронут; boot ~51 с (kernel 10 с + userspace 41 с), graphical.target через ~34 с, без SIM |
| Экран | DSI 720×1650@60, panel `xinli-ft8006s`, MDSS/DPU/DSI, подсветка |
| Ввод | тачскрин FT8006S (SPI, multitouch), Power/Volume (gpio-keys + PON), вибратор |
| Хранилище | UFS 64 ГиБ (rootfs на `sda8`), microSD (rw, hot-plug CD gpio88) |
| USB | gadget ADB + ACM (`18d1:4ee7`), DWC3/PHY, resume-перепривязка |
| Wi-Fi | WCN3990/ath10k, WPA2, ping 0 % |
| Bluetooth | hci0 (QCA UART), A2DP (SBC), авто-восстановление wedge таймером |
| Аудио | WCD937x + AW87390: динамик, earpiece, микрофон, джек; UCM2 (`rain-ucm`) |
| Питание | SMB1351 (зарядка, IRQ gpio84), SH366101 (SOC/SOH/энергия/OCV), VADC, thermal |
| CPU/GPU | cpufreq + cpuidle, Adreno 610 (SMMU/GMU/ZAP, devfreq) |
| Сенсоры | SSC/ADSP: акселерометр, освещённость, proximity; `hexagonrpcd` ×2; публикация в `net.hadess.SensorProxy` |
| Suspend/resume | `s2idle`; BT/ADB/сенсоры/ADSP переживают сон (сервисы-шимы) |
| Модем (control) | MPSS, QMI/QRTR, ModemManager, IMEI, регистрация LTE |
| SIM | оба слота; primary-GW provisioning на фактический слот; hot-swap без ребута |
| LTE data | IPA v4.2 + QMAP (`qmapmux0.0`), ping 0 %, HTTP 200 (Tele2) |
| APN | `mobile-broadband-provider-info` + `rain-apn.py` + `rain-cellular.timer`; lookup Tele2/MTS/Мегафон/Билайн |
| GNSS-стек | движок в модеме (QMI LOC/PDS) → MM Location → `gnss-share`; A-GPS-бандл `rain-loc-tool` |
| NFC | SN100U: `nfc0`, детект + активация, полный дамп MIFARE Classic 1K |
| Камеры | S5KJN1 (4080×3072 RAW10), Hi556 (2592×1944 RAW10), OV02B1B depth (1600×1200 RAW10), CAMSS/CSIPHY/CSID/TFE, EEPROM ×3; переключение `raincam` без ребута, превью `tools/camera/camshot.sh` |
| Мелочи | фонарик/вспышка (gpio68/85), RTC-компенсация, `qbootctl`, авто-восстановление модема |

## Частично / известные ограничения

| Компонент | Ограничение |
|---|---|
| **GNSS-фикс** | Движок видит энергию спутников (`$GPGSV` SNR 30–41), но не трекает их (`$GPGSA` пустой). Нужен тест на улице; `Set GNSS Constellation` в libqmi отсутствует |
| **PDC / carrier configs** | В разделе модема **312** конфигов; PDC store (25) — кэш активированных. Software-load через QMI блокируется `BundlingNotSupported` (любой chunk); platform-load работает, но это не тот тип. Tele2 активируется сам, другие операторы — нужна SIM. Подробно: [`docs/PDC-CARRIER-CONFIGS.md`](docs/PDC-CARRIER-CONFIGS.md) |
| **Операторы, кроме Tele2** | APN подставляется по MCC/MNC, но живая регистрация/data на MTS/Мегафон/Билайн не проверялись (нужна SIM). Для них нет конфига в PDC store |
| **USB-C role/PD** | data/charge работают; смена role/PD через WUSB3801 применяется не полностью |
| **NFC-метка** | Чтение MIFARE проверено на одной метке; писать/эмулировать не тестировали |
| **SAR (ADUX1050)** | libssc не отдаёт данные |
| **ISP (AE/AWB/цвет/LSC)** | Камеры отдают RAW Bayer; AE/AWB — userspace ISP-стек, не драйвер |
| **AF/VCM (GT9764)** | В Android чип отвечает на 0x0c (CCI-лог: 0 NACK), в mainline — NACK при всех проверенных питаниях/последовательностях. Осталась электрика VDD/VDDIO/load-switch — нужен мультиметр/схема. См. `docs/CAMERA.md` |
| **Голос (q6voice)** | Downlink проверен живым звонком; uplink был молчаливым. Найдены и исправлены три причины: CVD 2.3 (`qcom,cvd-v2.3`), TX topology 0x10F70 (вместо EC/NS 0x10F71) и uplink-capture 48 кГц/1 канал до старта PCM. Нужен повторный живой тест. См. `docs/CALL.md` |
| **CDSP** | Нет DT-узла и `cdsp.mdt` |
| **Suspend при BT** | Работает через userspace-шим (unbind serdev перед сном); в ядре механизма нет |
| **RTC** | Не PMIC, а SPMI APID ownership: RTC time-APID принадлежит другому EE (`write_ee != AP`), AP писать не может. Android и Ubuntu ведут одинаковый offset (`/data/vendor/time/ats_*` и `/var/lib/rtc-clock/state`), raw-счётчик общий. Менять RTC нельзя без рассинхронизации Android |

## Не работает / не проверено

| Компонент | Причина |
|---|---|
| Сканер отпечатка | Экспериментально, вне релизного образа: AP-драйвер (`silead_fp`), порт вендорского HAL и **живой кадр 64×64** работают (2026-12-09: `silfp_impl_set_capture_dump_flag(4)` + чтение глобалов HAL; same-finger NCC 0.61–0.77, different 0.13–0.16, матчер `tools/hal-port/fp-match.py`). TA-storage по-прежнему недоступен (`fp_storage_normal_style=0`, `AUTH_STEP -1023`) — для userspace-матчинга он не нужен. См. `docs/FINGERPRINT-STORAGE-PORT.md` |
| SMS | Не тестировались; голосовой стек q6voice уже поднят (см. выше) |
| HFP-звонки | Нужна BT-гарнитура |
| GPS-фикс | Нужен обзор неба |

## Что изменилось с прошлого статуса (2026-10-20)

- Ядро обновлено до **7.3**, rootfs — Ubuntu 26.04.1 (4 ГиБ образ, расширен до 19 ГиБ).
- **SIM слот 2** заработал: primary-GW provisioning на фактический слот
  (`uim-provision.sh`), cold boot + hot-swap проверены.
- **Динамический APN** для любого оператора: `rain-apn.py` (MCC/MNC →
  `serviceproviders.xml`), профиль `rain-cellular`, watchdog по реальному IPv4,
  таймер 20 с. Статический `90-NM-tele2.yaml` удалён.
- **Автовосстановление**: `rain-modem-enable.timer`, `rain-cellular.timer`,
  `rain-bt-recover.timer`; без SIM таймеры молчат.
- **NFC** доведён до чтения MIFARE Classic 1K (proprietary iface 0x80).
- **Suspend/resume**: BT, ADB, ADSP и сенсоры возвращаются (userspace-шимы).
- **RTC**: `rtc-clock` сохраняет/восстанавливает время, hardware RTC read-only.
- **UCM2**: `rain-ucm` (обёртка над `alsaucm -b -`), т.к. `alsaucm -c … set` сломан.
- **Инструменты**: `tools/hw-matrix.sh` (33 проверки с SIM), `tools/collect-baseline.sh`,
  `tools/pdc-coverage.py`.
- **Regdomain**: после resume `iw reg get` откатывался в `00` — добавлен
  `rain-wifi-regdom.service` (restore на suspend.target) и таймер сохранения
  страны; проверено `country CN` после resume.
- **Чистый dmesg**: `regulatory.db` теперь реально в pivot-initramfs
  (`country CN: DFS-FCC`); нераспаянный FS1599 (`fs15xx@34`) отключён — нет
  `sysfs_warn_dup` и i2c-retry; baseline 2026-12-02 — 606 строк без warn/err.
- **Fuel gauge STATUS**: исправлена инверсия бита `batt_dsg` (как в downstream) —
  `bms` больше не рапортует «discharging» при зарядке, upower не пишет
  `Conflicting charge/discharge state` и DisplayDevice показывает `charging`.
- **Скорость загрузки**: убран перезапуск ModemManager из `rain-gps.service`
  (NMEA продолжает идти без него), `rain-cellular.service` убран из
  `multi-user.target` (таймер — единственный триггер), а таймерные скрипты
  больше не блокируются на `mmcli` (timeout) — boot 2:29 → **~51 с**, цель
  graphical — через 34 с; замаскированы
  `apt-daily*`/`unattended-upgrades`.
- Полная история прошлого статуса: [`docs/STATUS-ARCHIVE-2026-10-20.md`](docs/STATUS-ARCHIVE-2026-10-20.md).

## Как перепроверить

```bash
# железо (нужен adb на Ubuntu-слоте)
tools/hw-matrix.sh

# базлайн для диффа после изменений
tools/collect-baseline.sh docs/baseline-$(date +%F).txt

# покрытие carrier-конфигов
adb shell 'qmicli -d qrtr://0 --pdc-list-configs=software' > /tmp/pdc.txt
tools/pdc-coverage.py --list /tmp/pdc.txt
```

## Документы

| Документ | Содержание |
|---|---|
| `docs/HARDWARE-MATRIX-2026-12-01.md` | полная матрица 67 компонентов, 55 на 100 % |
| `docs/PDC-CARRIER-CONFIGS.md` | что реально в PDC store и почему остальное не грузится |
| `docs/CELLULAR-DATA-BRINGUP.md` | история вывода LTE data (IPA/QMAP/UIM) |
| `docs/NFC.md` | SN100U, proprietary iface, MIFARE |
| `docs/GPIO-PIN-MAP.md` | карта всех пинов, включая LPI-киллеры |
| `docs/SENSORS-SSC.md` | hexagonrpcd/SSC и публикация сенсоров |
| `docs/RTC.md` | RTC PM6125: SPMI ownership, offset `ats_*`/`rtc-clock`, почему RTC не пишется |
| `AGENTS.md` | грабли, находки, правила тестирования |
