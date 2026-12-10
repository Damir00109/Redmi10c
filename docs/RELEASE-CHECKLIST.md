# Релизный образ: сборка, прошивка, приёмка

Дата: 2026-12-08. Ветка: `v7.3.0`. Устройство: Redmi 10C (`fog`/`rain`, SM6225).

Этот документ — короткий чек-лист «собрать вылизанный образ и проверить,
что всё рабочее на месте». Историю bring-up и грабли см. в `AGENTS.md`,
`STATUS.md` и тематических `docs/*.md`.

## 1. Что входит в релиз

| Артефакт | Содержимое |
|---|---|
| `boot-linux.img` | Linux 7.3 (`kernel.patch`) + pivot-initramfs (mount `PARTLABEL=cust` → switch_root) |
| `boot-display-console-rescue.img` | rescue: консоль на экране и USB ACM, без rootfs |
| `linux_rootfs.sparse.img` | Ubuntu 26.04.1 (systemd) для раздела `cust`, ~1.6 ГиБ sparse |
| `sha256sums.txt` | контрольные суммы |

Android на слоте `A` не трогается. Всё экспериментальное (сканер
отпечатка, hal-port) в релизный образ не включено.

## 2. Сборка

```bash
# зависимости хоста (Debian/Ubuntu)
sudo apt install git make python3 cpio gzip xz-utils zstd rsync \
  gcc-aarch64-linux-gnu binutils-aarch64-linux-gnu \
  android-sdk-libsparse-utils adb fastboot

# прошивки + sensors (один раз, тянется из GitHub-релиза)
tools/fetch-firmware.sh

# полный цикл: ядро → rescue → модули → rootfs → boot-linux → dist/
tools/build-release.sh
```

Скрипт идемпотентен: `build.sh` сбрасывает `out/src/linux` и заново
применяет `kernel.patch`, поэтому сборка не зависит от прошлых правок.
Тяжёлая часть — `rootfs/build-rootfs.sh` (apt в chroot через qemu, 20–40 мин).

Ручной эквивалент:

```bash
./build.sh
make -C out/src/linux O="$PWD/out/build/linux-7.3.8" ARCH=arm64 \
  CROSS_COMPILE=aarch64-linux-gnu- modules -j"$(nproc)"
make -C out/src/linux O="$PWD/out/build/linux-7.3.8" ARCH=arm64 \
  CROSS_COMPILE=aarch64-linux-gnu- INSTALL_MOD_PATH="$PWD/out/build/linux-7.3.8" \
  modules_install
sudo env REDMI="$PWD" bash rootfs/build-rootfs.sh
REDMI="$PWD" bash rootfs/tools/pack-boot-linux.sh
```

Ожидаемые размеры: rescue ~53 МиБ (лимит `fastboot boot` — 57.5 МиБ),
`boot-linux.img` ~53 МиБ, rootfs sparse ~1.6 ГиБ.

## 3. Прошивка

Текущий ABL не принимает `fastboot boot` (`Load Error`), поэтому рабочий
цикл — прошить в `boot_b` и переключить слот:

```bash
adb reboot bootloader                  # из Android
fastboot flash boot_b rootfs/out/boot-linux.img
fastboot flash cust   rootfs/out/linux_rootfs.img
fastboot set_active b
fastboot reboot
```

`rootfs/out/linux_rootfs.img` (raw) используется вместо sparse: у
`fastboot` 34.0.5-debian сломан разбор sparse-файлов на этом хосте.

Возврат в Android: `adb reboot bootloader && fastboot set_active a && fastboot reboot`.
Если `adb` не отвечает — Power + Volume Down → fastboot.

## 4. Приёмка

```bash
# ждём Ubuntu (adb должен стать online, обычно ~60 с)
adb wait-for-device
adb shell 'systemctl is-system-running; systemctl --failed --no-legend | wc -l'

# полная матрица железа (34 проверки)
tools/hw-matrix.sh

# срез для диффа (dmesg + юниты + версии)
tools/collect-baseline.sh docs/baseline-$(date +%F).txt
```

Критерии готовности:

- `systemctl is-system-running` = `running`, failed units = 0;
- `hw-matrix`: 0 FAIL (SKIP допустим без SIM/метки/наушников);
- `dmesg` без новых warn/error относительно прошлого baseline;
- boot: kernel ~10 с, userspace ~35–40 с, graphical.target ~30–35 с;
- `uname -r` = `7.3.0-dirty` (патч применён поверх v7.3);
- **root fs вырос до `cust`** (~19 ГиБ): `df -h /` → 19G, занято ~10 %;
- **Bluetooth поднят при cold boot**: `hciconfig hci0` → `UP RUNNING`,
  `rfkill list bluetooth` → soft blocked: no;
- `adb` работает без диалога авторизации (ключ хоста зашит в образ);
- Wi-Fi: `iw reg get` → `country CN`, `ping 1.1.1.1` 0 % потерь;
- `pactl info` → system PulseAudio, `Default Sink` — Speaker.

Результаты прогона **2026-12-09** (образ собран с нуля, холодная загрузка):
`docs/hw-matrix-2026-12-09.md` (34 OK / 0 FAIL / 1 skip) и
`docs/baseline-2026-12-09.txt`. Boot 48.3 с (kernel 10.2 + userspace 38.1),
suspend/resume `success=1 fail=0`.

## 5. Что проверить руками (не покрыто автоматикой)

- Wi-Fi: ассоциация с `Xiaomi_E4C4` и ping (если сеть доступна);
- LTE: SIM в любом слоте → `qmapmux0.0`, ping/HTTP (если есть SIM);
- звонок: downlink/uplink (см. `docs/CALL.md`);
- камеры: `raincam rear|front|depth` + `tools/camera/camshot.sh`;
- NFC: метка MIFARE (`nfc-mfdump dump`);
- suspend/resume: `systemctl suspend`, кнопка Power;
- BT: `hciconfig hci0 up`, наушники A2DP.

## 6. Откат

- Android: `fastboot set_active a && fastboot reboot` (слот `A` не изменялся).
- Ядро: предыдущий `boot_b` можно сохранить перед прошивкой:
  `fastboot fetch boot_b /tmp/boot_b-stable.img` (или взять из релиза).
- Rootfs: `cust` перезаписывается целиком; пользовательские данные
  прошлого образа не переносятся.
