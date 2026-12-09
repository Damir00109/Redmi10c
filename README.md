# Redmi10c

Mainline Linux на Xiaomi Redmi 10C (`rain`/`fog`, Qualcomm SM6225 «Khaje»):
ядро **7.3** + Ubuntu 26.04.1 на разделе `cust`, Android сохранён на слоте A (dual-boot).

Актуальный статус: [`STATUS.md`](STATUS.md). Полная матрица по компонентам:
[`docs/HARDWARE-MATRIX-2026-12-01.md`](docs/HARDWARE-MATRIX-2026-12-01.md).
Заметки по граблям и находкам: [`AGENTS.md`](AGENTS.md).

## Что в репозитории

| Каталог | Назначение |
|---|---|
| `kernel.patch`, `kernel.config`, `build.sh` | Ядро: единый патч поверх Linux `v7.3`, конфиг, сборка `Image.gz`+DTB+initramfs |
| `initramfs/` | Rescue-initramfs (shell на экране и через USB ACM, без rootfs) |
| `rootfs/` | **Ubuntu-rootfs**: `build-rootfs.sh`, `pivot-init` (mount `cust` → `switch_root`), `tools/rain-overlay/` (systemd-юниты, netplan, скрипты), `tools/rain-loc-tool.c` (A-GPS) |
| `tools/` | `fetch-firmware.sh` (прошивки + sensors из релиза), `hw-matrix.sh` (30 проверок железа), `collect-baseline.sh`, `pdc-coverage.py`, `pack-firmware.sh`, `regen-patch.sh`, `boot-and-check.sh` |
| `docs/` | Разборы bring-up (GPU, IPA, cellular, …) |

## Поддерживаемые устройства

| Устройство | Codename | SoC | DTS |
|---|---|---|---|
| Xiaomi Redmi 10C | `fog` | SM6225 (Khaje) | `sm6225-xiaomi-fog.dts` |
| Xiaomi Redmi 10C / Redmi 10 (India) | `rain` | SM6225 (Khaje) | `sm6225-xiaomi-rain.dts` |
| Xiaomi Redmi 10C (вариант SM6115+PM6125) | `fog` | SM6115 + PM6125 | `sm6225-xiaomi-fog-sm6115.dts` |

Собранный по умолчанию DTB — `sm6225-xiaomi-fog.dtb`. Проверено на живом
устройстве: **Redmi 10C (`fog`)**, слот `b`.

## Быстрый старт

```bash
# 1. зависимости (Debian/Ubuntu)
sudo apt install git make python3 cpio gzip xz-utils zstd rsync \
  gcc-aarch64-linux-gnu binutils-aarch64-linux-gnu adb fastboot

# 2. закрытые прошивки + sensors (hexagonrpcd/musl) — из GitHub-релиза
tools/fetch-firmware.sh

# 3. полный релиз одной командой: ядро -> rescue -> модули -> rootfs -> dist/
tools/build-release.sh

# 4. прошивка: rootfs в cust, boot-образ в boot_b (Android на слоте A цел)
fastboot flash boot_b rootfs/out/boot-linux.img
fastboot flash cust   rootfs/out/linux_rootfs.img
fastboot set_active b && fastboot reboot
```

Отдельные шаги и приёмка описаны в `docs/RELEASE-CHECKLIST.md`. Быстрая
пересборка ядра — `tools/rebuild-rescue.sh`; переключение слотов: из Ubuntu
`qbootctl -s a|b`, из Android `setprop sys.powerctl reboot,bootloader` →
`fastboot set_active b`.

## Что уже работает (кратко)

Экран 720×1650 (наш panel-драйвер + апстрим `msm`), GPU Adreno 610, тачскрин
(мультитач), **все три кнопки**, Wi-Fi WCN3990, Bluetooth + **A2DP-аудио**,
**аудио (динамик/earpiece/микрофон/джек, UCM2)**, USB/ADB, UFS + SD, CPU/cpufreq,
термалка (без троттлинга), зарядка + fuel gauge, фонарик/вспышка, вибро,
suspend/resume, **сенсоры** (SSC: акселерометр/свет/proximity +
`net.hadess.SensorProxy`), **модем + SIM в обоих слотах** (LTE data, hot-swap,
primary-GW provisioning), **динамический APN** для любого оператора,
NetworkManager, **NFC** (SN100U, чтение MIFARE Classic 1K), **камеры**
(S5KJN1 50 МП и Hi556, RAW10 через CAMSS), **GPS-стек** (движок в модеме, MM
Location + `gnss-share`, A-GPS-бандл), **голос** (q6voice: downlink проверен
живым звонком, uplink починен и ждёт живого теста). Ограничения: сканер
отпечатков вынесен в отдельную ветку **`feature/fingerprint`** (драйверы,
HAL-порт, живой кадр 64×64, экспериментальный матчер); в стабильной
**`v7.3.0`** кода и отладочных инструментов отпечатка нет,
SMS/HFP не тестировались, GPS-фикс требует обзора неба, полный PDC-импорт
carrier-конфигов не работает на этой прошивке. Детали — `STATUS.md`,
`docs/FINGERPRINT-STORAGE-PORT.md` и `docs/PDC-CARRIER-CONFIGS.md`.

## Что внутри

| Файл/папка | Назначение |
|---|---|
| `kernel.patch` | Единый патч поверх Linux `v7.3` с USB/PHY/DWC3/TypeC/UFS/pinctrl/clk/Bluetooth фиксами, bringup-драйверами зарядки/АКБ (`smb1351`, `sh366101`) и тачскрином (`fts_spi`) |
| `kernel.config` | Рабочий `.config` (USB/PHY/UFS/gadget включены, драйверы отключены по минимуму) |
| `initramfs/display-console-rescue-init` | Initramfs: shell на экране (`/dev/console`) и через USB ACM (`/dev/ttyGS0`), без rootfs |
| `initramfs/busybox.config` | Конфиг для статической сборки busybox под aarch64 |
| `build.sh` | Один скрипт: clone → patch → build kernel → build initramfs → pack boot image |
| `tools/build-release.sh` | Полный релиз одной командой: ядро + rescue → модули → rootfs → `boot-linux.img` → `dist/` с sha256 |
| `rootfs/build-rootfs.sh` | Ubuntu 26.04 rootfs: apt в chroot (qemu binfmt) → пользователи → `rain-overlay` → `rain-loc-tool` → ext4 + sparse |
| `rootfs/pivot-init` | initramfs: монтирует `PARTLABEL=cust` и делает `switch_root` в Ubuntu |
| `rootfs/tools/rain-overlay/` | systemd-юниты и скрипты: `rain-stable-boot`, `rain-bt`, `sensors-setup` + `hexagonrpcd-*`, `rain-gps` + `gnss-share`/`gnss-keepalive`, `uim-provision`/`uim-hotplug`, `qcom-firmware-stage`, netplan, udev-правила |
| `rootfs/tools/rain-loc-tool.c` | A-GPS-бандл вендорского HAL через libqmi напрямую (UTC-время, SUPL, режим, XTRA-орбиты) — `qmicli` этого не умеет |
| `tools/fetch-firmware.sh` | Тянет из GitHub-релиза `firmware/` (ADSP/модем/WLAN/BT/GPU/тач), `qcom/` (-R дерево) и `sensors/` (hexagonrpcd + musl) |
| `out/` | Локальные исходники, сборка и готовый образ (не коммитятся) |

## Проверено на устройстве

Проверенный локальный образ `out/boot-display-console-rescue.img`
(на текущем ABL грузится через `fastboot flash boot_b` + `set_active b`,
см. «Загрузка на телефон»):
- Загружается временно через `fastboot boot ...` (без постоянной прошивки).
- Поднимает USB gadget ACM (`/dev/ttyACM0` на хосте).
- Shell отвечает через `screen /dev/ttyACM0 115200` (при первом подключении может потребоваться `Ctrl-C` для получения приглашения).
- UFS определяется, ядро видит партиции.
- **GPU (Adreno 610) работает**: `CONFIG_DRM_MSM=y`, включены `gpu`/`gpucc`/`gmu`/`adreno_smmu` (SMMU больше не отключён), `mdss`/`dispcc`. `/dev/dri/card0` + `renderD128`, devfreq `simple_ondemand`, частоты 465/600/785/820/980 МГц, PLL0 (ZONDA, 930 МГц) → OUT_MAIN (465 МГц). ZAP-шейдер грузится из `qcom/sm6225/a610_zap.mdt` (+`.b00/.b01/.b02`). Разбор и грабли — `docs/GPU-BRINGUP.md`.
- `arm-smmu 59a0000.iommu` (Adreno/GPU SMMU) **включён** (был отключён до GPU bringup).
- Пересечение `reserved-memory` framebuffer и Android carveouts убрано — `OVERLAP DETECTED` исчез.
- `regulatory.db` включена в initramfs — `cfg80211` больше не ругается на firmware.
- UFS regulator warnings (`vdd-hba-supply`, `vccq-supply`) убраны.
- Wi-Fi `vdd-3.3-ch1` и vibrator dummy-regulator warnings убраны.
- Шумное логирование regulator core и fw_devlink dependency cycles приглушено (`rdev_info`/`pr_info` → `rdev_dbg`/`pr_debug`).
- Спам UFS/SCSI (`Well-known LUN`, `logical blocks`, `Write cache`, `Write Protect`, `Attached SCSI disk`, список партиций `sda: sda1 ...`) убран — `sdev_printk`/`sd_printk` → `sdev_dbg`/`pr_debug`.
- В cmdline добавлен `quiet loglevel=3` — на экран/консоль идут только warnings/errors; `dmesg` по-прежнему полный.
- Остаются **только 2 firmware/bootloader предупреждения**, не фиксимые в ядре:
  - `[Firmware Bug]: Kernel image misaligned at boot, please fix your bootloader!`
  - `psci: [Firmware Bug]: failed to set PC mode: -3`
- Из `.config` вырезаны мусорные built-in драйверы: Intel (e1000/e1000e/igb/igbvf/ixgbe/i40e/ice), Marvell (sky2, mvneta, mvpp2), Hisilicon HNS/HNS3, ThunderX, SMSC, TI, Freescale ENETC, TUN/TAP/VETH/VIRTIO_NET и др.
- Дополнительно убраны: PCI/PCIe host controllers, USB host HCD, USB HID/storage, SATA/PATA/RAID, MMC/SD, SND, IIO, media, HID-периферия других вендоров.
- Отключены все vendor-платформы в `Platform selection` — оставлен только `ARCH_QCOM`. Вместе с ними выпали чужие clock/pinctrl/soc-драйверы (`hisi_rng`, `imx_sm_bbm_key`, `pinctrl_bcm2835` и т.п.).
- Убраны драйверы без `depends on ARCH_*`: XEN, CAN, NET_DSA, ChromeOS EC, USB-net адаптеры, ethernet PHY/MAC (`QCOM_EMAC` в т.ч.), Broadcom Wi-Fi/BT, чужие MFD-PMIC (AXP20X, RK8XX, MT63xx, TPS*, ROHM, SEC, HI6421), MTD flash (CFI/PHYSMAP/DENALI/SPI_NOR), TPM TIS, TI/NXP/Cadence/misc.
- Выключены целые мёртвые подсистемы: `CONFIG_ACPI` (DT-only устройство), `CONFIG_KVM`/`VIRTUALIZATION`/`PARAVIRT`, `CONFIG_HIBERNATION`, IPMI, PS/2-стек (`MOUSE_PS2`/`KEYBOARD_ATKBD`), USB host `ISP1760`, ULPI.
- Результат: `dmesg` сократился с ~2200 строк до ~316 строк, образ с 17.61 MiB до 7.81 MiB; никаких ошибок/timeout/deferred/sync_state. Из конфига выкинуто всё лишнее: DRM/MEDIA/NFS/9P/ATA/SAS/MTD/8250-serial/VIRTIO/KEXEC/AUDIT/PERF/BPF/SCMI/IPV6/NETFILTER, лишние USB-gadget-функции, чужие clock/pinctrl/interconnect-драйверы других SoC. Wi-Fi стек (CFG80211/MAC80211) оставлен `=m` — не попадает в Image. ⚠️ `QCOM_CLK_SMD_RPM` и `SM_GPUCC_6115` обязательны: rpmcc/gpucc — реальные провайдеры клоков в sm6225.dtsi, без них всё висит на EPROBE_DEFER.
- UFS по-прежнему работает и видит диск/партиции (проверено через `/dev/sd*` и `dmesg`).
- Зарядка и АКБ работают: включён `&i2c2`, добавлены минимальные bringup-драйверы `smb1351` (charger, SE2 `i2c@4a88000`) и `sh366101` (fuel gauge, SE1 `i2c@4a84000`). `/sys/class/power_supply/` содержит `battery`, `bms`, `usb`; статус `Charging`/`Full`, SOC, напряжение, ток и температура читаются. Software Jeita по температуре из `bms`.
- Заодно ожив Type-C контроллер `wusb3801` на `i2c2` — `port0`/`port0-partner` видны в `/sys/class/typec/`.
- Лог почищен: убран `earlycon`/`stdout-path` (ранил `earlycon: stdout-path framebuffer0 not found`), `irq-gpios`/`check boot id`/`no irq_gpio` переведены в FTS_INFO (нормальный путь — драйвер берёт `spi->irq`), добавлен `vccq-max-microamp` на ufshc, вибратору дан always-on `vib_vcc` fixed-regulator (убирает `supply vcc not found`), в `fts_ts_id` добавлен `{"fts"}` (убирает `no spi_device_id` warning), прототипы в `focaltech_core.h` разблокированы из `#if`-гардов + добавлены `fts_gesture_switch`/`set_*` — сборка без `-Wmissing-prototypes`. В dmesg остались только info-строки.
- Thermal работает: в `sm6225.dtsi` добавлена `tsens0` (SROT@0x4410000/TM@0x4411000, SPI 275/190 — идентично sm6115, подтверждено дампом Android `/proc/device-tree`) + 4 thermal-zones с индексами сенсоров из вендорного DT (cpu=6, cpuss=10, mdm=13, gpu=15). Живые температуры в `/sys/class/thermal/`. Cooling-maps пока нет (нет cpufreq cooling device) — только мониторинг.
- Vibrator работает и проверен физически: `gpio-vibrator` на TLMM gpio36, input `event0` с FF rumble; `vibtest /dev/input/event0 <ms>` в initramfs дёргает мотор через настоящий EVIOCSFF/EV_FF ioctl (статический aarch64 бинарь, не MMIO-поки — devmem по TLMM на этом чипе вешает шину). Важно: **нельзя** давать ноде pinctrl с gpio36 — gpiod и pinctrl дерутся за пин (`pin already requested` → probe -EINVAL). `vcc-supply` указывает на always-on `vib_vcc` fixed-regulator.
- Тачскрин end-to-end проверен: реальные evdev-события с координатами/давлением (`MT_X=360 MT_Y=903 MT_PRESS=37..51 BTN_TOUCH=1`), IRQ fts_ts инкрементится при касаниях. Input-нода: `/dev/input/event4` (`fts_ts`, может сдвигаться при добавлении устройств).
- Термистор вспышки работает: `pm6125_adc` + канал `camera_flash_therm` (ADC5_GPIO1_100K_PU, ch 0x52, 100K-PU, ratiometric); читается как `in_temp_camera_flash_therm_input` в миллиградусах (~33°C). `CONFIG_IIO=y` + `QCOM_SPMI_ADC5=y`.
- SD-карта работает: `sdhc_2` (mmc@4784000, `sdhci-msm-v5`) + `CONFIG_MMC_SDHCI_MSM=y`; QDSD-пады 117-119, `broken-cd` (CD gpio88 в reserved). Карта видна как `/dev/mmcblk0`, SDR104, чтение 77 MB/s.
## Требования к хосту

```bash
sudo apt install git make python3 cpio gzip \
  gcc-aarch64-linux-gnu binutils-aarch64-linux-gnu \
  adb fastboot
```

## Прошивки (закрытые блобы)

Проприетарные прошивки **не хранятся в git** (покрыто `.gitignore`). Они лежат
asset'ом в релизе основного репо и подтягиваются скриптом:

```bash
tools/fetch-firmware.sh    # скачать firmware-<date>.tar.zst и распаковать в initramfs
tools/pack-firmware.sh     # (обратное) собрать архив прошивок для нового релиза
```

Релиз: `https://github.com/Damir00109/Redmi10c/releases/tag/firmware-2026.09.25`
(asset `redmi10c-firmware.tar.zst`: ADSP, модем, WLAN/BT, GPU (ZAP/GMU/SQE),
тачскрин FocalTech, аудио-усилители).

Переопределяется переменными `FIRMWARE_REPO` / `FIRMWARE_TAG`.

## Сборка

```bash
cd Redmi10c
./build.sh
```

Результат: `out/boot-display-console-rescue.img` (~11.5 MiB).

## Релизы alpha (GitHub Actions)

Воркфлоу [`.github/workflows/alpha.yml`](.github/workflows/alpha.yml) собирает
всё из исходников и публикует в **prerelease** с тегом `alpha-…`:

| Артефакт | Что это | Куда |
|---|---|---|
| `boot-linux.img` | ядро (`v7.3` + `kernel.patch`) + pivot-initramfs | `fastboot boot boot-linux.img` |
| `boot-display-console-rescue.img` | rescue-образ (консоль на экране и через USB ACM) | `fastboot boot` |
| `linux_rootfs.sparse.img` | Ubuntu 26.04 | `fastboot flash cust …` |
| `sha256sums.txt` | контрольные суммы | — |

Запуск: Actions → *alpha* → **Run workflow** (тег можно задать вручную), либо
пуш тега `alpha*`.

- boot собирается на `ubuntu-24.04` (кросс-компилятор `aarch64-linux-gnu`),
  rootfs — на `ubuntu-24.04-arm` (нативно, без qemu);
- прошивки подтягиваются из релиза `firmware-2026.09.25` (`tools/fetch-firmware.sh`);
- **ADB работает без диалога авторизации**: публичный ключ хоста зашит в
  `rootfs/tools/rain-overlay/etc/adb/adb_keys`, дополнительно можно положить
  свой ключ в секрет репозитория `ADB_PUBKEY`;
- логин в rootfs: пользователь `rain`, пароль `rain` (root: `rain`).

## Загрузка на телефон

Телефон должен быть в fastboot. **Важно:** active slot должен быть `b`, иначе Android-dtbo из активного слота наложится на mainline DTB и загрузка сломается.

На текущем ABL `fastboot boot` перестал принимать образы
(`Failed to load/authenticate boot image: Load Error`). Рабочий цикл —
прошить наш образ в `boot_b` и переключить слот; Android на слоте `A`
остаётся нетронутым:

```bash
fastboot flash boot_b rootfs/out/boot-linux.img
fastboot set_active b
fastboot reboot
```

Разово (если ABL снова начнёт принимать): `fastboot set_active b && fastboot boot <img>`.
Rescue-образ (`out/boot-display-console-rescue.img`) грузится так же, но
без rootfs — только консоль.

## Подключение к shell

Через USB ACM:

```bash
screen /dev/ttyACM0 115200
```

На экране телефона тоже должен быть терминал (fbcon).

## Возврат на Android

```bash
fastboot set_active a
fastboot reboot
```

slot `a` остаётся нетронутым fallback.

## Текущее состояние

Ubuntu-rootfs уже собирается (`rootfs/build-rootfs.sh` → `out/linux_rootfs.sparse.img`)
и грузится через pivot-init (`rootfs/tools/pivot-init` → `PARTLABEL=cust`).
Актуальный список работающего/ограничений — [`STATUS.md`](STATUS.md),
полная матрица — [`docs/HARDWARE-MATRIX-2026-12-01.md`](docs/HARDWARE-MATRIX-2026-12-01.md),
автопроверка железа — `tools/hw-matrix.sh`.
