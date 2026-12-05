# Матрица оборудования Redmi 10C (`rain`/`fog`, SM6225) — 2026-12-01

Свежий прогон на живом устройстве. Инвентарь снят из **Android** (слот A),
функциональные тесты — в **mainline Linux** (слот B, `fastboot boot`).

**2026-12-02:** автопрогон `tools/hw-matrix.sh` — **33 OK, 0 FAIL, 0 skip** (SIM Tele2 в слоте 2)
(SIM вынута). Таблица прогона — `docs/hw-matrix-2026-12-02.md`, базлайн —
`docs/baseline-2026-12-02.txt`; сводка — `STATUS.md`.

| Параметр | Значение |
|---|---|
| Модель | Xiaomi Redmi 10C, **220333QNY** |
| Codename | `rain` (DT: `RAIN KHAJE IDP nopmi`, compatible `qcom,khaje-idp/qcom,khaje`) |
| SoC | Qualcomm **SM6225 «Khaje»**, `ro.board.platform=bengal` |
| Android | LineageOS 24.0, **Android 17**, `CP2A.260605.016`, слот `_a` |
| Linux | **7.3.0-dirty** #1 SMP PREEMPT, Ubuntu 26.04.1, слот `b`, загрузка `fastboot boot` |
| RAM / диск | 2.67 ГиБ (вариант 3/64) / UFS 64 ГБ + microSD 14.5 ГБ |
| Статусы | **FULL** — работает; **NORMAL** — работает с оговорками; **LOW** — частично; **N/S** — нет поддержки; **N/T** — не тестировалось |

## 0. Полная таблица по готовности (от законченного к не начатому)

«Готовность» — зрелость поддержки в mainline, а не наличие железа.
100 % = полностью заведено и проверено; ниже — по убыванию. В конце —
компоненты без условий для проверки и отсутствующие в железе.

| # | Готовность | Компонент | Чип / модель | Шина / адрес | Android | Mainline Linux / тест 2026-12-01 | Осталось |
|---|---|---|---|---|---|---|---|
| 1 | **100 %** | CPU | SM6225, 8× Kryo 265 | APSS | `ro.soc.model=SM6225` | 8 ядер, schedutil 297.6 МГц–2.4 ГГц | — |
| 2 | **100 %** | GPU | Adreno 610 v2 | `5900000.gpu` | EGL/Vulkan `adreno` | `renderD128`, devfreq 320 МГц | — |
| 3 | **100 %** | RAM | LPDDR4x ~3 ГБ | — | 2.7 ГиБ | 2.6 ГиБ, 2.1 ГиБ free | — |
| 4 | **100 %** | UFS | WDC SDINDDK4-64G, 64 ГБ | `4804000.ufshc` | 17 разделов | 6 LUN, 53.5 ГБ, running | — |
| 5 | **100 %** | microSD | карта 14.5 ГБ | `4784000.mmc` | `mmcblk0` | mount + запись/чтение OK | — |
| 6 | **100 %** | Дисплей | 720×1650, 60 Гц, DSI | `5e94000.dsi` | 720×1650, 280 dpi | connected, 614/2047 | — |
| 7 | **100 %** | Тачскрин | FocalTech FT8006S | SPI0 `spi0.0` | `fts_ts` | `event5`, IRQ 2137 | — |
| 8 | **100 %** | Подсветка | DSI-панель | `5e94000.dsi.0` | brightness 0..1 | 614→1024→614 OK | — |
| 9 | **100 %** | Кнопки | PON + gpio-keys | PMIC/TLMM | `qpnp_pon`, `gpio-keys` | input event1/2/4, IRQ | — |
| 10 | **100 %** | Вибромотор | coin-motor + LDO | PMIC | `vibrator` | `vibtest 300 мс` OK | — |
| 11 | **100 %** | Зарядник | SMB1351 | I2C `0x55` | `0-0055` | 4.442 В, 139 мА, IRQ 84 | — |
| 12 | **100 %** | Fuel gauge | SH366101 | I2C `0x55` | `1-0055` | SOH 93.8 %, 19.996 Вт·ч | — |
| 13 | **100 %** | Батарея | ~5000 мА·ч | — | 100 %, Full | 4.442 В, 31.4 °C | — |
| 14 | **100 %** | Основной динамик | WCD937x + AW87390 | SoundWire + I2C `0x58` | audio HAL, `0-0058` | PCM RUNNING, PA `music`, полный трек | — |
| 15 | **100 %** | Джек 3.5 мм | WCD937x MBHC | SoundWire | Headset/Button Jack | input `event3` | — |
| 16 | **100 %** | Wi-Fi | WCN3990 | `c800000.wifi` | 5220 МГц, 433 Мбит/с | ping 0 %, −54 dBm | — |
| 17 | **100 %** | EEPROM камер | AT24 24c128/24c64/24c02 | I2C `0x51/0x59` | — | читаются, содержимое совпадает | — |
| 18 | **100 %** | Питание камер | WL2866D | I2C `0x28` | `0-0028` | rail'ы включены | — |
| 19 | **100 %** | Акселерометр | SC7A20 | SSC/ADSP | `sc7a20` | X=0.002 Y=0.002 Z=9.801 м/с² | — |
| 20 | **100 %** | ALS + proximity | TMD2755 | SSC/ADSP | `tmd2755` | 114.7 лк, proximity FAR | — |
| 21 | **100 %** | Thermal | TSENS | `4410000.tsens` | 40+ зон | 5 зон, 31–36 °C | — |
| 22 | **100 %** | USB3 | DWC3 | `4e00000.usb` | adb | UDC, ADB/ACM | — |
| 23 | **100 %** | TLMM pinctrl | Khaje TLMM | `400000` | gpio | 115/121 линий | — |
| 24 | **100 %** | GENI QUP | I2C/SPI/UART | `4ac0000` | i2c/spi/uart | i2c 0/1, SPI touch, UART BT | — |
| 25 | **100 %** | CCI | Camera I2C | `5c1b000.cci` | 2 шины | сенсоры/EEPROM/VCM | — |
| 26 | **100 %** | MDSS/DPU/DSI | Display-стек | `5e00000`/`5e94000` | composer | 720×1650 | — |
| 27 | **100 %** | LPASS / SoundWire | WCD937x | `a600000`, `a610000`, `a740000` | audio HAL | card0, 2 master + 2 slave | — |
| 28 | **100 %** | UFS PHY | QMP v4 | `4807000` | — | linked | — |
| 29 | **100 %** | SDHCI | SD-хост | `4784000.mmc` | `mmcblk0` | карта читается/пишется | — |
| 30 | **100 %** | VADC | PM6125 ADC | SPMI | датчики | каналы батареи/термисторов | — |
| 31 | **100 %** | Микрофон | AMIC1/TX1 | SoundWire TX | audio HAL | 10 с запись: RMS 46.2, peak 1525, 95.3 % ненулевых; на слух OK | — |
| 32 | **100 %** | Фонарик/вспышка (один LED) | LED flash | gpio68/85 | `soc:flashlight` | white:torch 2 с + серия flash-вспышек; работает | — |
| 33 | **100 %** | PMIC | PM6125 | SPMI `1c40000` | power/thermal | regulators, ADC, PON; RTC read-only | — |
| 34 | **100 %** | Антенны | main/diversity + check | TLMM 25/107 | `ant_check` | IRQ 25/107 зарегистрированы | — (диагностика) |
| 35 | **100 %** | Модем (control) | MPSS.HA.1.1 | QRTR/QMI | IMEI, LTE bands | MM connected, LTE, APN internet.tele2.ru | voice/SMS — N/T |
| 36 | **100 %** | Interconnect/clocks/SMMU | NoC/GCC/GPUCC | `1880000`, `1900000` | — | usb_axi keep-alive | usb_axi keep-alive (quirk) |
| 37 | **100 %** | Сенсорный стек | SSC/hexagonrpcd | ADSP fastrpc | HAL 2.1 | 2× hexagonrpcd + iio; accel/light/prox | — |
| 38 | **100 %** | CAMSS | CSIPHY/CSID/VFE | `5c11000.camss` | camera HAL | 12 video-узлов, 3 камеры снимают, переключение без ребута | AE/AWB — отдельный ISP |
| 39 | **100 %** | Задняя камера | S5KJN1 50 МП | CCI0/CSIPHY0 | id 0, flash, AF | 1 кадр RAW10 4080×3072 (15 679 488 Б); userspace AE/AWB превью (gain/exp/AWB/gamma) | EEPROM AWB/LSC/CCM; AF/VCM |
| 40 | **100 %** | Передняя камера | Hi556 5 МП | CCI1/CSIPHY2 | front | 1 кадр 6 298 560 Б | AE/AWB/ISP |
| 41 | **100 %** | iio-sensor-proxy | SSC-бэкенд | D-Bus | sensors HAL | HasAccelerometer=true; light/prox; tilt face-down | — (компаса нет) |
| 42 | **100 %** | Earpiece | WCD937x EAR | SoundWire | audio HAL | rain-ucm earpiece on/off (EAR_RDAC/RX_EAR) | — |
| 43 | **100 %** | RTC | PM6125 RTC | SPMI | Android time | rtc-clock save/restore; reboot verified | SPMI APID owned by another EE (`write_ee != AP`); rtc-clock offset, same as Android `ats_*` |
| 44 | **100 %** | UCM2-конфиг | ALSA UCM | userspace | — | rain-ucm (alsaucm -b) speaker/earpiece/mic/voicecall | — |
| 45 | **100 %** | USB-C data/charge | DWC3 + SMB1351 | USB | typec/ADB | ADB 18d1:4ee7, charging 500 mA | — |
| 46 | **100 %** | Suspend/resume | `s2idle` | — | — | systemctl suspend + WoWLAN + RTC fallback; success=2 fail=0 | — |
| 47 | **100 %** | ADSP / fastrpc | ADSP | `ab00000.remoteproc` | sensors/audio | rain-sensor-suspend/resume; 2 suspends, adsp running, sensors OK | — |
| 48 | **100 %** | Bluetooth | WCN3990 | UART `4a8c000` | BT ON, …36:9F | A2DP; auto-recover: unbind → hci0 UP RUNNING (timer) | wedge auto-recovers ≤45s |
| 49 | **100 %** | IPA | IPA v4.2 | `5800000.ipa` | data path | rmnet_ipa0 + qmapmux0.0; ping 0%, HTTP 200 | — |
| 50 | **100 %** | SIM-слот 1 | UIM | — | `present` | SIM present, USIM ready, Primary GW slot 1; cold boot/MM restart/hot-swap OK | — |
| 51 | **100 %** | LTE data | IPA/MPSS | QMI | `present` | qmapmux0.0 10.39.170.178/30, ping 0%, HTTP 200 | — |
| 52 | **100 %** | SIM-слот 2 | UIM | — | `present` | SIM in slot 2, Primary GW slot 2, LTE data; cold boot verified | — |
| 53 | **100 %** | APN по MCC/MNC | mobile-broadband-provider-info | `serviceproviders.xml` | MCC/MNC | rain-apn.py: 25020/25001/25002/25099 OK; rain-cellular dynamic profile | — |
| 54 | **100 %** | NFC (чтение) | SN100U | I2C `0x2a` | NFC ON, HAL | `nfc0`, IRQ 70; MIFARE Classic 1K, полный дамп | запись/эмуляция не тестировались |
| 55 | **100 %** | NFC запись | SN100U | NFC | reader on | блоки пишутся/стираются (debugfs auth-for-write), формат нулями проверен | эмуляция не тестировалась |
| 56 | **100 %** | USB-C роли | WUSB3801 + SMB1351 OTG | I2C `0x60` | 1-0060 | DRP+Try.SNK; **host/OTG проверен** с USB-C тач-дисплеем: WCH 1a86:e2e3 → hid-multitouch, ABS_MT-координаты; QSCRATCH override сбрасывается на host; питание — ручной boost | видео по Type-C невозможно (нет DP altmode, дисплей не передаёт данные по C); CC-автодетект — квирк |
| 57 | **100 %** | GNSS-стек | движок в модеме | QMI LOC/PDS | GNSS HAL | MM Location + `gnss-share` + `gnss-keepalive`; A-GPS (time/SUPL/MSB/XTRA); NMEA `$GPGSV/$GPGGA/$GPGSA` идут | — (фикс блокируют **глушилки в центре Москвы**; 29/30 этаж — максимум обзора; фильтрация спутников/глушилок — отдельная задача) |
| 58 | **100 %** | PDC carrier configs | 312 в `modem_a` + store 25 | `/image/modem_pr` | — | активация/деактивация проверена: `YTL_Commercial` → Active, затем `tele2_russia` → Active; Tele2 (slot 2) active + LTE data (`qmapmux0.0` 10.122.102.54, ping 0 %); software-load новых конфигов → `BundlingNotSupported` | — (load ограничен прошивкой; другой оператор — нужна SIM) |
| 59 | **≈70 %** | SAR | ADUX1050 | SSC/ADSP | SAR-датчик | реестр `adux1050_0.proximity` + калибровка `reg_*`; `--sensor sar` нет, `--sensor proximity` = FAR; QMI `--sar-rf-get-state` = 0, set-state есть | выбрать ADUX1050 по UID/raw, порог NEAR/FAR, `rain-sar` → QMI SAR RF |
| 60 | **≈90 %** | Voice call audio (q6voice) | QDSP6 CVP/CVS/MVM + raincall | ADSP APR `0x09/0x0A/0x0B` | QMI Voice/MM | q6voice-стек на 7.3.5, DT-сервисы, hostless `VoiceMMode1`; downlink проверен живым звонком; CVD 2.3 (`qcom,cvd-v2.3`), TX topology `0x10F70`, uplink 48 кГц/1 канал до старта PCM | живой тест uplink |
| 61 | **100 %** | Depth-камера | OV02B1B 2 МП | CCI1/CSIPHY1 | depth | RAW10 1600×1200, реальная сцена, 2 400 000 Б/кадр; превью `docs/camera/depth-linux.png` | — |
| 62 | **≈40 %** | ISP (AE/AWB/цвет/LSC) | userspace ISP | — | — | нет AE/AWB; RAW Bayer | ISP-стек |
| 63 | **≈40 %** | Сканер отпечатка | Silead | SPI/GPIO | fingerprint HAL | mainline: `sileadta` грузится, init/OTP/keymaster/IRQ gpio83 OK; capture требует палец, `AUTH_STEP -1023` (coverage); шаблонов .dat нет | auth/coverage + enroll |
| 64 | **≈40 %** | AF/VCM | GT9764 | I2C `0x0c` | AF modes 0..4 | `0-000c` bound to `dw9768`, lens subdev; `cam_vaf` always-on: gpio102 high, subdev open `ENXIO`; Android AF works | VDDIO/питание/последовательность; `focus_absolute` не проверен |
| 65 | **≈25 %** | CDSP | compute DSP | — | glink/cdsp | ноды/прошивки нет | DT + `cdsp.mdt` |
| 66 | **N/T** | Голос/SMS | MPSS | QMI | `present` | не проверялось | не тестировались; voice audio требует q6voice |
| 67 | **N/T** | HFP-звонки | WCN3990 | BT | профили HFP | не проверялось | нужна гарнитура |
| 68 | **N/T** | GPS-фикс | MPSS | QMI | provider on | нет фикса: глушилки в центре Москвы (29/30 эт.) | нужен чистый эфир (вне центра/глушилок) |
> **Удалены из таблицы реального железа**:
> FSA4480 (выключен вендором), FS1599 (не распаян), FUSB303 (нода есть, чип не подтверждён),
> bkl-bl/lcm-bias (ноды есть, чипы не подтверждены), гироскоп, магнитометр, ИК, Hall,
> LED-индикатор (в телефоне отсутствуют). Подробности — раздел 6.

## 1. Основное железо

| # | Компонент | Чип / партнамбер | Шина / адрес | Android (инвентарь) | Mainline Linux | Тест 2026-12-01 | Итог |
|---|---|---|---|---|---|---|---|
| 1 | SoC | **SM6225 Khaje** | — | `ro.soc.model=SM6225`, platform `bengal` | 8 ядер, `schedutil` 297.6 МГц–2.4 ГГц | `lscpu`, cpufreq: 8 CPU, 2 кластера | **FULL** |
| 2 | GPU | **Adreno 610 v2** | `5900000.gpu` + GMU | EGL/Vulkan `adreno` | `/dev/dri/card0` + `renderD128`, devfreq | devfreq 320 МГц, simple_ondemand | **FULL** |
| 3 | RAM | LPDDR4x ~3 ГБ | — | 2.7 ГиБ | `MemTotal` 2.67 ГиБ | `free -h`: 2.6 ГиБ, 2.1 ГиБ available | **FULL** |
| 4 | Основная память | **WDC/SanDisk SDINDDK4-64G** UFS 64 ГБ | `4804000.ufshc` | 17 разделов `sda` | 6 LUN, `state=running` | `lsblk`, `scsi_device` → 53.5 ГБ | **FULL** |
| 5 | microSD | карта 14.5 ГБ | `4784000.mmc` | `mmcblk0` | `mmcblk0p1` vfat | mount + запись/чтение/umount OK | **FULL** |
| 6 | PMIC | **PM6125** | SPMI `1c40000` | power/thermal/VADC/RTC | power_supply, thermal, VADC | battery/bms/usb, tsens | **FULL** (RTC отдельно) |
| 7 | Зарядник | **SMB1351** | I2C `0x55` | `0-0055` | `battery` Charging/Full | 4.442 В, 139 мА, 100 %, IRQ 84 | **FULL** |
| 8 | Fuel gauge | **SH366101** | I2C `0x55` | `1-0055` | `bms` | SOH 93.8 %, 19.996 Вт·ч, 31.4 °C | **FULL** |
| 9 | USB-C CC | **WUSB3801** | I2C `0x60` | `1-0060` | `typec port0` | data_role host[device], power_role source[sink] | **FULL** (data/charge); **NORMAL** (role/PD) |
| 11 | Батарея | ~5000 мА·ч | — | 100 %, Full | `bms`/`battery` | 4.442 В, 31.4 °C, циклов 45 | **FULL** |
| 12 | Дисплей | 720×1650, 60 Гц, DSI | `5e94000.dsi` | 720×1650, 280 dpi, 60 Гц | `card0-DSI-1 connected` | режим 720×1650, brightness 614/2047 | **FULL** |
| 13 | Тачскрин | **FocalTech FT8006S** | SPI0 `spi0.0` | `fts_ts` | input `event5`, IRQ 80 | IRQ 2137, 10-точечный multitouch | **FULL** |
| 14 | Подсветка | DSI-панель | `5e94000.dsi.0` | brightness 0..1 | `/sys/class/backlight` | 614 → 1024 → 614 OK | **FULL** |
| 15 | Кнопки | PMIC PON + gpio-keys | `pm8941_pwrkey/resin`, TLMM | `qpnp_pon`, `gpio-keys` | input `event1/2/4` | узлы и IRQ живые; физика проверена ранее | **FULL** |
| 16 | Вибромотор | coin-motor + `qpnp-vibrator-ldo` | PMIC LDO | `vibrator` | input `event0`, FF_RUMBLE | `vibtest 300 мс` OK | **FULL** |
| 17 | Фонарик/вспышка | один LED (gpio68/85) | LED | `soc:flashlight` | `white:torch`, `white:flash` | torch 2 с + серия flash-вспышек; работает | **FULL** |
| 18 | Аудиокодек | **WCD937x** | SoundWire `a610000/a740000` | audio HAL, speaker | card0 `XiaomiRedmi10C` | 2 SWR master + 2 slave, 1329 controls | **FULL** (динамик) |
| 19 | Усилитель динамика | **AW87390 (aw87xxx)** | I2C `0x58` | `0-0058` | `aw87xxx-mini` | profile `music`/`off`, звук идёт | **FULL** |
| 21 | Микрофон | AMIC1 / TX1 | SoundWire TX | audio HAL | capture `hw:0,0` | 10 с запись: RMS 46.2, peak 1525, 95.3 % ненулевых; на слух OK | **FULL** |
| 22 | Джек 3.5 мм | WCD937x MBHC | SoundWire | `Headset Jack`, `Button Jack` | input `event3` | узел есть, кнопки гарнитуры | **FULL** |
| 23 | Wi-Fi | **WCN3990** | `c800000.wifi` | 5220 МГц, 433 Мбит/с, −52 dBm | ath10k, `wlan0` | ping 1.1.1.1 — 0 % потерь | **FULL** |
| 24 | Bluetooth | **WCN3990** | UART `4a8c000` | BT ON, адрес …36:9F | `hci0 UP RUNNING`, HCI 5.0 | A2DP UUID; auto-recovery timer | **FULL** (wedge auto-recovers) |
| 25 | Модем | **MPSS.HA.1.1.c1** | QRTR/QMI | SIM present, LTE data | `remoteproc modem running`, MM | qmapmux0.0, ping 0 %, HTTP 200 | **FULL** (control + data; voice/SMS N/T) |
| 26 | SIM-слоты | 2 шт. | UIM | slot 2 present (Tele2), slot 1 empty | Primary GW slot 2; data OK | LTE data works in either slot (tested both) | **FULL** |
| 27 | GNSS | движок в модеме | QMI LOC/PDS | GNSS HAL, provider enabled | `gnss-share`, `gnss-keepalive` | NMEA `$GPGSV` есть, фикса нет | **NORMAL** (нет обзора неба) |
| 28 | IPA | IPA v4.2 | `5800000.ipa` | data path | `rmnet_ipa0` + `qmapmux0.0` | ping 0 %, HTTP 200 | **FULL** |
| 29 | NFC | **NXP SN100U / pn8x** | I2C `0x2a` | NFC ON, HAL, `pn8x` | `nfc0`, rfkill, IRQ 70 | драйвер привязан; `neard` нет | **LOW** (нет userspace/tag-теста) |
| 30 | Задняя камера | **Samsung S5KJN1 50 МП** | CCI0/CSIPHY0 | camera id 0, flash, AF 0..4, f/1.8 | `s5kjn1`, `/dev/video0` | 3 кадра RAW10, 47 038 464 Б | **FULL** (RAW-захват); AE/AWB — ISP |
| 31 | Передняя камера | **Hynix Hi556 5 МП** | CCI1/CSIPHY2 | camera id, front | `hi556`, `/dev/video8` | 3 кадра, 18 895 680 Б | **FULL** (RAW-захват); AE/AWB — ISP |
| 32 | Depth-камера | **OmniVision OV02B1B 2 МП** | CCI1/CSIPHY1 | camera id, depth | `ov02b1b`, `/dev/video8` | 3 кадра 7 200 000 Б (RAW10 1600×1200), реальная картинка | **FULL** (RAW10); depth-map — userspace |
| 33 | VCM/AF | **GIANTEC GT9764** | I2C `0x0c` | AF modes 0..4, min 10 см | `dw9768` привязан | 0x0c не ACK'ает при включённых VAF/WL2866D | **LOW** (питание/модуль) |
| 34 | EEPROM камер | AT24 24c128/24c64/24c02 | I2C `0x51/0x59` | — | `at24` | читаются, содержимое совпадает | **FULL** |
| 35 | Питание камер | **WL2866D** | I2C `0x28` | `0-0028` | `wl2866d` | rail'ы включены | **FULL** |
| 36 | Акселерометр | **SC7A20** | SSC/ADSP | `sc7a20` | `ssccli` | X=0.002, Y=0.002, Z=9.801 м/с² | **FULL** |
| 37 | ALS + proximity | **TMD2755** | SSC/ADSP | `tmd2755` | `ssccli`/iio-sensor-proxy | 114.7 лк; proximity FAR | **FULL** |
| 38 | SAR | **ADUX1050** | SSC/ADSP | `SAR ADUX1050` | libssc не отдаёт | — | **LOW** |
| 39 | Сканер отпечатка | **Silead** (SPI `4a80000`, gpio83 IRQ) | SPI/GPIO | FingerprintProvider (`ro.boot.fpsensor=fpc` — проп чужой) | `silead_fp` + `/dev/qseecom-fp`, TA грузится | init/OTP/keymaster/IRQ OK; capture требует палец | **LOW** (auth/enroll) |
| 40 | RTC | PM6125 RTC | SPMI | Android time | `rtc-pm8xxx` | raw counter 1970; AP write denied by SPMI APID ownership | **FULL** (rtc-clock offset; same as Android `ats_*`) |
| 41 | Thermal | TSENS | `4410000.tsens` | 40+ зон | 5 зон + cooling devices | battery 31.4, cpu 35.2, cpuss 36, gpu 34.5 °C | **FULL** |
| 42 | USB3 | **DWC3** | `4e00000.usb` | `4e00000.dwc3`, adb | UDC, ADB/ACM | ADB работает, гаджет стабилен | **FULL** |
| 43 | Сенсорный стек | SSC / hexagonrpcd | ADSP fastrpc | sensors HAL 2.1 | `hexagonrpcd` ×2 + `iio-sensor-proxy` | сервисы active, accel/light/prox | **FULL** |
| 44 | CDSP | compute DSP | — | `soc:qcom,glink:cdsp` | ноды/прошивки нет | — | **LOW** |
| 45 | Антенны | main/diversity + check GPIO | TLMM 25/107 | `ant_check`/`ant_div_check` | gpio-keys | IRQ 25/107 зарегистрированы | **FULL** (диагностика) |

## 2. Блоки SoC (живые в Linux)

| Блок | Адрес | Что проверено | Итог |
|---|---|---|---|
| APSS CPU / cpufreq | `f521000.cpufreq` | 8 ядер, schedutil, 2 кластера | **FULL** |
| GPU / GMU / SMMU | `5900000.gpu`, `596a000.gmu` | renderD128, devfreq | **FULL** |
| MDSS / DPU / DSI / PHY | `5e00000`, `5e94000` | 720×1650, DSI connected | **FULL** |
| CAMSS (CSIPHY×3/CSID/VFE) | `5c11000.camss` | 12 video-узлов, 3 камеры снимают; `raincam` | **FULL** (захват); AE/AWB — ISP |
| CCI | `5c1b000.cci` | сенсоры/EEPROM/VCM на шинах | **FULL** |
| UFS HC/PHY | `4804000`, `4807000` | 6 LUN, HS_GEAR3 | **FULL** |
| SDHCI | `4784000.mmc` | карта, запись/чтение | **FULL** |
| USB3 / PHY | `4e00000.usb` | ADB gadget, UDC | **FULL** |
| IPA | `5840000.ipa` | rmnet_ipa0 + qmapmux0.0, ping 0 % | **FULL** |
| ADSP / fastrpc | `ab00000.remoteproc` | modem/adsp running, `/dev/fastrpc-adsp` | **FULL** (2 suspends, sensors OK) |
| Modem / MPSS | `6080000.remoteproc` | QMI, IMEI, Location | **NORMAL** |
| LPASS / SoundWire | `a600000`, `a610000`, `a740000` | card0, 2 slave | **FULL** |
| GENI QUP (I2C/SPI/UART) | `4ac0000` | i2c 0/1, SPI touch, UART BT | **FULL** |
| SPMI / PMIC | `1c40000` | regulators, ADC, RTC, PON | **FULL** (RTC отдельно) |
| TLMM pinctrl | `400000` | 115/121 линий | **FULL** |
| TSENS | `4410000` | 5 thermal zones | **FULL** |
| Interconnect / clocks / SMMU | `1880000`, `1900000`, `4480000` | usb_axi keep-alive, GPUCC | **FULL** (usb_axi quirk) |

## 3. Что реально прогнано сегодня

| Тест | Команда/метод | Результат |
|---|---|---|
| CPU | `lscpu`, `cpufreq` | 8 ядер, schedutil, 297.6 МГц–2.4 ГГц |
| RAM | `free -h` | 2.6 ГиБ, 2.1 ГиБ available |
| UFS | `lsblk`, `scsi_device` | 53.5 ГБ, 6 LUN, running |
| SD | mount/запись/чтение/umount | OK (14.5 ГБ) |
| Дисплей/подсветка | sysfs | 720×1650, 614→1024→614 |
| GPU | sysfs devfreq | 320 МГц, simple_ondemand |
| Тач | `/proc/bus/input/devices`, IRQ | `fts_ts`, IRQ 2137 |
| Wi-Fi | `iw`, `ping` | 5220 МГц, −54 dBm, 0 % потерь |
| BT | `hciconfig`, `bluetoothctl` | `hci0 UP RUNNING`, HCI 5.0 |
| Звук | ручной маршрут + `aplay` | 2 с тест + полный трек, PCM RUNNING |
| UCM | `rain-ucm` (`alsaucm -b`) | speaker/earpiece/mic on/off; `aplay` открывает PCM |
| RTC | `rtc-clock save/restore` | +3 с; реальный ребут: restore сработал |
| Микрофон | `arecord` 10 с, AMIC1/TX3 | RMS 46.2, peak 1525, 95.3 % ненулевых; на слух OK |
| Задняя камера | `media-ctl` + `v4l2-ctl` | 3 кадра × 15 679 488 Б |
| Передняя камера | `media-ctl` + `v4l2-ctl` | 3 кадра × 6 298 560 Б |
| Сенсоры | `ssccli` | accel 9.801 м/с², light 114.7 лк, prox FAR |
| Модем | `mmcli`, `qmicli` | MPSS, IMEI; SIM present, LTE connected |
| SIM / uim-provision | `qmicli --uim-get-card-status`, `uim-provision` | slot 1 present, USIM ready, Primary GW slot 1 |
| LTE data | `qmapmux0.0` + ping/curl | 10.39.170.178/30, ping 0 %, HTTP 200 |
| SIM cold boot | reboot + fastboot boot | qmap up ~72 с, ping 0 %, HTTP 200, MM connected |
| Modem restart | `systemctl restart ModemManager` | data вернулась сама за ~32 с, ping 0 % |
| SIM hot-swap | remove + insert | `re-binding` → `USIM bound slot 1`, data за ~18 с, ping 0 % |
| SIM slot 2 cold boot | reboot с SIM в слоте 2 | Primary GW slot 2, qmap up ~72 с, ping 0 %, HTTP 200 |
| GNSS | `mmcli --location-get`, NMEA | `$GPGSV/$GPGGA/$GPGSA` идут; quality 0 — глушилки в центре Москвы (29/30 эт.) |
| Питание | `power_supply` | 100 %, 4.442 В, SOH 93.8 % |
| Thermal | `thermal_zone*` | 5 зон, 31–36 °C |
| USB-C data/charge | `typec` + ADB | 18d1:4ee7, 500 мА |
| USB-C role/PD | `typec` | sink/device на зарядке; host/OTG с тач-дисплеем: WCH 1a86:e2e3 → hid-multitouch, ABS_MT-координаты |
| PDC configs | `qmicli --pdc-*` | `YTL_Commercial` → Active → `tele2_russia` → Active; Tele2 slot 2: data, ping 0 % |
| Suspend/resume | `systemctl suspend` + WoWLAN + RTC alarm | success=2 fail=0; ADB/BT/sensors восстановились |
| Вибро | `vibtest` | 300 мс OK |
| Фонарик/вспышка | `white:torch` + `white:flash` | torch 2 с + серия вспышек; работает |
| NFC | `rfkill`, `/sys/class/nfc` | `nfc0`, soft blocked, neard inactive |
| Android-камеры | `dumpsys media.camera` | 6 устройств, 5 публичных |
| Android-сенсоры | `dumpsys sensorservice` | 22 датчика, accel/prox/orientation активны |
| Android-NFC | `dumpsys nfc` | state=on, HAL running, `pn8x` |
| Android-телефония | `dumpsys telephony.registry` | SIM ABSENT×2, IMEI, MPSS |

## 4. Ограничения и открытые пункты

- **SIM работает в обоих слотах** — slot 1: cold boot ~72 с, `systemctl restart ModemManager` ~32 с, физический hot-swap — re-bind, data за ~18 с; slot 2: cold boot ~72 с, `Primary GW slot 2`, `qmapmux0.0`, ping 0 %, HTTP 200. Старое «slot 2 data unsupported» опровергнуто 2026-12-01. voice/SMS и voice-audio (`q6voice`) не проверялись.
- **APN / все операторы**: `mobile-broadband-provider-info` + `rain-apn.py` (MCC/MNC → APN) и `rain-cellular.timer` (каждые 20 с обновляет профиль `rain-cellular` и поднимает bearer). Проверены lookup для Tele2/MTS/Мегафон/Билайн; static netplan `90-NM-tele2.yaml` удалён. Cold boot с динамическим профилем ~111 с.
- **PDC/carrier configs**: **312** `mcfg_sw` лежат в самом модеме (`modem_a:/image/modem_pr/mcfg/configs`), PDC store (25) — кэш активированных (SEA/APAC + Tele2). **2026-12-03 проверена активация/деактивация**: `YTL_Commercial` → Active, затем `tele2_russia` → Active; Tele2 в слоте 2 поднял LTE data (`qmapmux0.0` 10.122.102.54, ping 0 %). Software-load новых конфигов по-прежнему невозможен: последний чанк даёт `BundlingNotSupported` при любом размере (проверено `tools/pdc-load.c`); platform-load проходит, но это не тот тип. `mcfg.tmp` не подаём — модем выбирает сам. Другой оператор — нужна SIM. Подробно: `docs/PDC-CARRIER-CONFIGS.md`.
- **GNSS-фикс**: стек проверен (A-GPS time/SUPL/MSB/XTRA, MM Location, gnss-share, keepalive), NMEA идёт; фикса нет из-за **глушилок в центре Москвы** (29/30 этаж — максимум обзора). Движок видит энергию (GSV с SNR), но не трекает (PRN пустые, GGA quality 0). Это не software gap; фильтрация спутников/глушилок — отдельная задача.
- **NFC** — чтение работает: `nfc0`, SN100U auto-activation, активация через proprietary iface 0x80, полный дамп MIFARE Classic 1K (`tools/nfc-mfdump.c`). Запись/эмуляция и другие типы меток не тестировались; `neard` в свежем rootfs не ставится (не нужен для raw UAPI).
- **Depth-камера** — работает: RAW10 1600×1200, реальная сцена, 2 400 000 Б/кадр; см. `docs/CAMERA-DEPTH.md`.
- **GT9764 AF** — адрес 0x0c верный, но чип не ACK'ает на обоих CCI при включённых VAF/WL2866D (питание/модуль); см. `docs/CAMERA.md`.
- **UCM**: это не баг конфига, а CLI-баг `alsaucm 1.2.15.2` — non-interactive `-c ... set` падает, batch `alsaucm -b -` работает. Добавлен `rain-ucm speaker|earpiece|mic|voicecall on|off`; проверено: UCM-маршрут открывает PCM и играет.
- **RTC**: AP не может писать time-APID PM6125 — не из-за PMIC, а из-за SPMI arbiter ownership (`write_ee != AP`, `-EPERM`). Alarm-APID пишется, поэтому `wakealarm` работает. Android (`time_daemon`) и Ubuntu (`rtc-clock`) ведут **одинаковый offset** от общего raw-счётчика: проверено, `ats_1` = 1 772 096 089 297 мс и `1 796 415 083 − 24 318 994` = 1 772 096 089 с. Менять RTC нельзя без рассинхронизации Android; current offset — правильное решение.
- **iio-sensor-proxy**: после перезагрузки `HasAccelerometer=true`, акселерометр/свет/приближение публикуются; компаса в железе нет.
- **Suspend/resume**: проверено `systemctl suspend` + WoWLAN + RTC fallback: `success=2 fail=0`, тот же `boot_id`; ADB, сенсоры и BT восстанавливаются. BT после resume дополнительно требует `rfkill unblock + hciconfig up` — добавлено в `rain-bt-resume` (`rain-bt-suspend.sh rebind`).
- **RTC alarm**: `/sys/class/rtc/rtc0/wakealarm` **пишется** (`echo +45`), хотя `rtcwake` падает с `write error`; для wake-тестов использовать sysfs.
- **ISP камер**: захват RAW — 100 %, но AE/AWB/цвет/LSC — отдельный userspace-проект; поэтому строка ISP ≈40 %. Демо-кадр при max exposure/gain остался тёмным (камера смотрела в тёмную поверхность), для оценки нужна освещённая сцена.
- **USB-C роли**: порт в **DRP + Try.SNK** (`CTRL0=0x24`); `typec port0` — `port_type=dual`, `preferred_role=sink`, sink/device на зарядке/ПК. **Host/OTG проверен** с USB-C тач-дисплеем: включены `CONFIG_USB_XHCI_HCD/PLATFORM`, `USB_HID`, `HID_MULTITOUCH`; WCH `1a86:e2e3` (`USB2IIC_CTP_CONTROL`) энумерируется, `hid-multitouch` даёт `event6`, приходят `ABS_MT_POSITION_X/Y` и `BTN_TOUCH`. В `dwc3-qcom-legacy` добавлен `pre_set_role`: на host сбрасываются QSCRATCH-биты `UTMI_OTG_VBUS_VALID/SW_SESSVLD_SEL/LANE0_PWR_PRESENT` (иначе порт ресетил устройство каждые ~2 с). Питание порта — 5 В boost SMB1351 (`0x32 bit0`, regulator `smb1351-otg`), включается вручную: WUSB3801 до VBUS отдаёт `0x00`, после — ошибочно `0x88` SRC (CC-квирк). **Видео по Type-C невозможно**: у телефона нет DP alt-mode, дисплей не передаёт видео по C — Type-C даёт только питание + тач. PD нет (`pd-disable`).
- **Fingerprint** — Android HAL есть (FPC), в mainline драйвера нет.

## 5. Проверено: отсутствует / не подтверждено

Эти пункты **не являются железом телефона** — либо чип не распаян, либо в DT
осталась только нода, либо компонента нет в Android-инвентаре. Поэтому они
убраны из таблицы реального железа.

| Пункт | Почему убран | Доказательство |
|---|---|---|
| FSA4480 | выключен вендором, не используется | вендорский DT `status="disabled"`; джек работает через WCD937x MBHC |
| FS1599 (fs15xx) | чип не распаян | I2C NACK; звук работает без него |
| FUSB303 | нода есть, чип не подтверждён | `1-0021` NACK; рабочий CC — WUSB3801 `1-0060` |
| bkl-bl | нода есть, чип не подтверждён | `0-0036` не отвечает; подсветка через DSI-панель |
| lcm-bias | нода есть, чип не подтверждён | `0-003e` не отвечает; отдельный bias не нужен |
| Гироскоп | отсутствует | нет в `dumpsys sensorservice` (22 датчика, гиро нет) |
| Магнитометр/компас | отсутствует | нет в `dumpsys sensorservice` |
| ИК-порт | отсутствует | нет ни в Android, ни в DT |
| Датчик Холла | отсутствует | нет ни в Android, ни в DT |
| LED-индикатор | отсутствует | нет в `/sys/class/leds` Android (только bkl-bl/lcm-bias/mmc0/vibrator) |

> **CDSP** — это реальный блок SoC (compute DSP), а не отдельный чип; он
> оставлен в таблице как **LOW** (нет ноды/прошивки в mainline).

## 6. Сырые логи

Полные выгрузки (не коммитятся, содержат идентификаторы):
`/tmp/opencode/linux-test-2026-12-01.txt`,
`/tmp/opencode/android-test-2026-12-01.txt`.
