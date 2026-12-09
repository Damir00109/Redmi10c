# AGENTS.md — заметки для агента

## Окружение

- Рабочий диск: `/mnt/128` (110 ГБ свободно, выделен под проект). CWD — `/mnt/128/Redmi10c`.
- `sudo` без пароля. `gh` залогинен как `Damir00109` (ssh). Git user.name/user.email не настроены.
- **Коммиты — только от Damir00109, без какой-либо атрибуции инструментов**: никаких
  `Generated with …`, `Co-Authored-By:` ботов и подобных трейлеров. Коммитить с
  `git -c user.name=Damir00109 -c user.email=internet00109@gmail.com commit`.
- Все зависимости сборки на месте: `aarch64-linux-gnu-gcc`, `adb`, `fastboot`, `mkbootimg`, `cpio`, `zstd`, `make`, `python3`.
- **Стиль mainline (2026-12-09)**: код в `kernel.patch` проходит
  `tools/check-style.sh` → `total: 0 errors, 2 warnings, 370 checks`
  (2 warning — политика «DT binding отдельным патчем», не код). Форматирование —
  `clang-format --style=file` из дерева 7.3; вендорский `fts_spi` переформатирован
  и получил SPDX, но CamelCase-поля оставлены (сверка с вендором). Новые файлы —
  только с `SPDX-License-Identifier`; Kconfig — help ≥4 строк. Детали:
  `docs/MAINLINE-STYLE.md`.
- `out/` — локальные исходники/сборка (в git не входит). Полная сборка с нуля — `./build.sh` (клонирует Linux `v7.3`, busybox, tinyalsa, mkbootimg).

## Структура репозитория

Репозиторий: https://github.com/Damir00109/Redmi10c — bring-up mainline-ядра на Xiaomi Redmi 10C (`fog`/`rain`, Qualcomm SM6225 «Khaje»).

- **`main`** — единственная стабильная ветка (2026-12-09 переведена на линию `v7.3.0` принудительной заменой; ветка `v7.3.0` после этого закрыта, её tip совпадал с `main`). Дерево: `kernel.patch` поверх Linux 7.3, `kernel.config`, initramfs, `build.sh`, полный Ubuntu-rootfs в `rootfs/`, доки. Старая orphan-история `main` (Ubuntu/OpenRC/Plasma, `notes/`, старые патчи, 2026-09-07) сохранена тегом **`archive/main-legacy-2026-09-07`** и достаётся из него.
- **`feature/fingerprint`** — экспериментальная разработка отпечатка (hal-port, TA-инструменты, отладочные `silead_fp`/`qseecom_fp`); в `main`/`v7.3.0` этих файлов нет. Стабильные фиксы туда переносить cherry-pick'ом, а не merge (cleanup-коммит удаляет отпечаточные файлы).
- Старые линии сохранены тегами: **`archive/kernel-7.1.5`** (бывшая ветка `kernel`, вся история уже внутри `v7.3.0`) и **`archive/nfc-2026-11-14`** (бывшая ветка `nfc`, её NFC-работы перенесены в `v7.3.0`). Remote-ветки `kernel`/`nfc` после этого удалены.

Вывод: актуальная разработка — в `main` (= `v7.3.0`); `feature/fingerprint` — отдельная экспериментальная линия; старые деревья — в тегах `archive/*`.

## Сборка и загрузка

- **ЖЕЛЕЗНОЕ ПРАВИЛО (2026-10-18, выучено на своей ошибке): эксперименты тестируются ТОЛЬКО через `fastboot boot <образ>`, НЕ через `fastboot flash`.**
  Механизм: загруженный один раз образ не остаётся в устройстве — если он уходит в ребут-цикл, телефон возвращается в рабочий Linux на прошитом `boot_b`.
  Если прошить экспериментальный билд (`fastboot flash boot_b`), цикл становится постоянным и устройство надо вытаскивать через fastboot вручную.
  Порядок: собрать → `fastboot boot` → проверить на живом → и только если всё хорошо, при необходимости прошить.
  **2026-12-06: `fastboot boot` на этом ABL перестал принимать образы**
  (`Failed to load/authenticate boot image: Load Error`), при этом
  `fastboot flash boot_b <img>` + `set_active b` работает. Рабочий цикл:
  `fastboot flash boot_b rootfs/out/boot-linux.img && fastboot set_active b
  && fastboot reboot`; возврат в Android — `set_active a`. Слот B — наш
  Ubuntu, при сбое ABL откатывается на A, так что это безопасно.


- `./build.sh` — полный цикл: clone linux v7.3 → kernel.patch → Image.gz + dtbs → busybox initramfs (zstd) → `out/boot-display-console-rescue.img`. Модули — отдельно (`make … modules modules_install`, см. ниже).
- `tools/fetch-firmware.sh` — скачивает проприетарные блобы из релиза `firmware-2026.09.25` (firmware/ + vendor-qcom/ для hexagonrpcd).
- `tools/build-hexagonrpcd.sh` / `tools/build-libssc.sh` / `tools/build-iio-sensor-proxy.sh` — собирают userspace SSC (`hexagonrpcd` 0.5.0 и `ssccli`/`libssc` 0.4.4) из исходников в `sensors/bin` + `sensors/lib-glibc`; оба бинарника glibc, поэтому musl-рантайм после них удаляется. Требуют `meson`/`ninja`, aarch64-пакеты `libglib2.0-dev`, `libqmi-glib-dev`, `libprotobuf-c-dev` и ядерный UAPI `misc/fastrpc.h`. Третий собирает `iio-sensor-proxy` 3.9 с SSC-бэкендом (заменяет `rain-sensor-bridge.py`). Детали — `docs/SENSORS-SSC.md`.
- `tools/rebuild-rescue.sh` — быстрая пересборка в уже настроенном дереве (initramfs через `zstd -19`, как build.sh — 2026-10-17).
- `tools/hw-matrix.sh` — автопрогон железа на живой системе (33 проверки с SIM: systemd/CPU/GPU/DSI/ввод/питание/шины/радио/аудио/сенсоры/камеры/RTC/typec). `tools/collect-baseline.sh` — срез для диффа. `tools/pdc-coverage.py` — сопоставление PDC store с деревом `mcfg_sw`.
- `tools/boot-and-check.sh` — загрузка + проверка.
- `regen-patch.sh` — перегенерация `kernel.patch` из дерева `out/src/linux`.
- Загрузка на устройство: `fastboot set_active b && fastboot reboot bootloader`, затем `fastboot boot out/boot-display-console-rescue.img` (слот B, ничего не прошивается; Android цел на слоте A; rootfs — Ubuntu на разделе `cust`). Лимит `fastboot boot` ~57.5 МиБ.
- Консоль на устройстве: USB gadget ACM → `screen /dev/ttyACM0 115200` (иногда нужен Ctrl-C для prompt'а), плюс shell на экране.

## Статус железа (актуально: STATUS.md, 2026-12-05)

Работает: DSI/тач/подсветка, USB gadget, UFS+microSD, Wi-Fi,
BT+A2DP, LTE data (IPA/QMAP), модем+MM/QMI, оба слота SIM, зарядка
SMB1351 + fuel gauge, thermal/cpufreq, GPU Adreno 610, сенсоры SSC,
NFC (чтение/запись), все три камеры RAW10, фонарик/вспышка,
suspend/resume, аудио (динамик/earpiece/микрофон), голос (downlink;
uplink fix ждёт живого теста), RTC через offset `rtc-clock`.

В разработке: GPS-фикс (environment/глушилки), ACDB/ECNS, SMS,
HFP, AE/AWB/LSC/CCM для камер, AF/VCM (нужно железо), fingerprint
(auth/enroll), CDSP. Не работает: сканер отпечатков (auth/enroll),
AF/VCM без доступа к питанию.

## Соседняя папка: /mnt/128/rootfs-ubuntu

Независимая сборка rootfs Ubuntu Server 26.04.1 (resolute) для раздела `cust`.
- `build-rootfs.sh` — проверен, работает (binfmt qemu-aarch64 с флагом F, qemu копировать не нужно).
- `cache/` — cloudimg rootfs tarball скачан. `tools/rain-overlay` + `pivot-init` извлечены из ветки `main`.
- `out/linux_rootfs.sparse.img` (~1.6G) — flash: `fastboot flash cust ... && fastboot continue`.
- Модули ядра: `make ... O=<abs path> modules` + `modules_install INSTALL_MOD_PATH=out/build/linux-7.3` → lib/modules/`7.3.0-dirty` (O= требует АБСОЛЮТНЫЙ путь). Wi-Fi/ath10k/сенсоры и наш ADSP — built-in (`=y`): ADSP идёт через `qcom_q6v5_pas` (`auto_boot=true`), а `QCOM_Q6V5_ADSP=m` — драйвер для других SoC и в цепочке не участвует. С 2026-10-18 `QCOM_FASTRPC=y`: в userspace не осталось ни одного `modprobe`.
- Rootfs на systemd; overlay — в git (`rootfs/tools/rain-overlay`), OpenRC-вариант больше не используется.

## Ubuntu-образ: вылизанное состояние (2026-10-10)

`boot_b` = `rootfs-ubuntu/out/boot-linux.img` (pivot-init → cust), rootfs = 3G ext4 на sda8.
Загрузка ~44с (graphical.target ~22с), `is-system-running: running`, 0 failed.

- **ADB**: adbd + FunctionFS (`CONFIG_USB_CONFIGFS_F_FS=y`), composite-гаджет ADB+ACM `18d1:4ee7`, ключ хоста в `/etc/adb/adb_keys`. Без F_FS гаджет не поднимается вообще.
- **Wi-Fi**: цепочка qcom-firmware-stage→qrtr-ns→rmtfs→tqftpserv→qcom-modem-start; дальше `ath10k_snoc` пробивается сам (deferred probe ждёт WLAN DSP, отдельного юнита нет). PD-маппер — только in-kernel (`QCOM_PD_MAPPER`). Сеть `Xiaomi_E4C4` задаётся netplan-файлом overlay `rootfs/tools/rain-overlay/etc/netplan/90-NM-wifi.yaml` (NetworkManager создаёт из него профиль `Xiaomi_E4C4`); отдельных сервисов `qcom-wifi-connect`/`netplan-wpa-wlan0` в цепочке нет.
- **`/dev/null` EACCES при старте**: ядро создаёт ранние devtmpfs-ноды с mode 660 → dbus умирал до фикса udev'ом. Решено chmod'ом в pivot-init ПОСЛЕ `mount --move` (на `/newroot/dev`, иначе бьёт по затенённым статическим нодам) + `zz-dev-nodes.conf` в `/etc/tmpfiles.d`.
- **`/` принадлежал uid 1000**: `rsync -a` в смонтированный образ проставляет владельца исходной папки на корень образа → tmpfiles "unsafe path transition". Фикс в build-rootfs.sh (chown 0:0 + find -uid утечки после rsync).
- **logind**: гонка с dbus (стартовал до выдачи шины, висел без имени → мёртвая кнопка питания, user@1000 failed). Drop-in `Requires/After=dbus.service` + `Restart=always`.
- **qbootctl**: скрипт парсил `Active slot:`, бинарь пишет `Current slot:` + на холодном старте слот не читается ~7с → ретрай-цикл 30с в `qbootctl-mark.sh`.
- **networkd-dispatcher**: гонка с dbus → `Restart=on-failure` drop-in.
- **Маскирован балласт**: snapd, cloud-init*, apport, lvm2, iscsi, lxd-installer, ua-*, secureboot-db, vgauth, motd-news, update-notifier-*, xfs_scrub, mdcheck/mdmonitor, fwupd-refresh, sysstat, NM-wait-online, wpa_supplicant.service, systemd-networkd(.socket). Список — в mask-цикле build-rootfs.sh.
- **Ядро**: `CONFIG_BT_RFCOMM=y`( +TTY), `CONFIG_BT_BNEP=y` — иначе bluetoothd не поднимает RFCOMM-профили. `USB_CONFIGFS_F_FS=y` — ADB.
- **RTC — не «hardware write-protect», а SPMI APID ownership (2026-12-05, разобрано по `kernel_sm6225`):** vendor `pm6125_rtc` (`qcom,pm8941-rtc`) без `allow-set-time`, vendor `rtc-pm8xxx.c` тогда возвращает `-EACCES`; но главное — `spmi-pmic-arb.c` при `write_ee != pmic_arb->ee` (AP = EE0) отклоняет запись в APID с `-EPERM` (`disallowed SPMI write to sid=..., addr=...`). RTC time-APID принадлежит другому EE, alarm-APID — AP, поэтому `wakealarm` пишется. **Android/сток делает то же самое**: `/vendor/bin/time_daemon` (`capabilities SYS_TIME`) читает `/dev/rtc0`, но хранит **offset** в `/data/vendor/time/ats_*` (8-байт ms). Проверено: RTC counter `24 382 732`, epoch `1 796 478 819`, `ats_1` = `1 772 096 089 297 ms` → `rtc + ats/1000 ≈ now` (±2 с). Ubuntu `rtc-clock` (`/var/lib/rtc-clock/state` = `epoch counter`) даёт тот же offset: `1 796 415 083 − 24 318 994 = 1 772 096 089`. Менять RTC нельзя — рассинхронизирует Android; `allow-set-time` бесполезен (SPMI вернёт `-EPERM`). Стоковый DT: без sdam/nvram/time_genoff. UEFI-путь: `xiaomi,fog` добавлен в `qcom_scm_qseecom_allowlist` → qseecom/uefisecapp поднимаются, efivars читается (15 переменных, `mount -t efivarfs efivarfs <mnt>`). Запись НОВЫХ переменных трастлет отбрасывает → `qcom,uefi-rtc-info` НЕ включать (probe падает -ENOENT). Компенсация: `rtc-clock` + `fake-hwclock` (~6с в буте). Стоковый DTB: `/mnt/128/fdt-stock-fog.dtb`+`.dts`. Подробно: `docs/RTC.md`.
- **Переключение слотов без fastboot**: из Ubuntu `qbootctl -s a|b`; из Android `setprop sys.powerctl reboot,bootloader` → fastboot.
- **Ubuntu → fastboot (проверено 2026-10-17)**: `reboot bootloader` РАБОТАТЕТ из коробки — `qcom-pon` (CONFIG_POWER_RESET_QCOM_PON=y) регистрирует reboot-mode, `pm6125.dtsi` `pon@800` имеет `mode-bootloader=<0x2>`/`mode-recovery=<0x1>`. ~6с до fastboot. Никакой IMEM/syscon магии не нужно. Sysrq/EDL не трогать.
- **`adb reboot` (без аргументов) НЕ перезагружает Ubuntu (2026-12-09)**: adbd завершается, systemd перезапускает его, система остаётся в том же boot. Работают `adb shell reboot`, `adb shell 'systemctl reboot'`, `adb shell 'reboot bootloader'`.
- **fastboot flash sparse — сломан на хосте**: fastboot 34.0.5-debian падает `Error reading sparse file` на чанке 2/3, если скармливать **sparse-образ**. Шить надо **raw** `rootfs/out/linux_rootfs.img` — fastboot сам нарежет его на sparse-чанки (проверено 2026-12-09: 1.8G за ~53с). Обход через Android+Magisk (`adb push img /sdcard/ && adb shell 'su -c "dd if=/sdcard/img of=/dev/block/by-name/XXX bs=4M"'`, cust=sda8, boot_b=sde33, ~103 МБ/с) — на случай совсем сломанного fastboot. Проверка: ext4 magic `53 ef` @1080, `ANDROID!` @0.
- **rootfs IMG_SIZE_MB=1800 < cust**: образ умышленно меньше `cust` (реально ~19.1G на sda8). `rain-grow-rootfs.service` в sysinit-фазе (`Before=local-fs.target`) ждёт `by-partlabel/cust`, падает обратно на `/dev/sda8` и делает `resize2fs` — после первого бута `/` = 19G (проверено cold boot). Если сервис не отработал — вручную `resize2fs /dev/sda8`.
- **Android slot A**: кастом-ROM `CP2A.260605.016` (Android 17), Magisk root (`su -c id` → uid 0), product=rain, stock DT "RAIN KHAJE IDP nopmi". IMEM там: `qcom,msm-imem@c125000`, `restart_reason@65c`, `restart@440b000`=qcom,pshold.
- **Известный шум в dmesg (не регрессии, 2026-10-18)**: `PLL(0) lock failed` / `DSI PLL(0) lock failed, status=0x0` — намеренно возвращённый лог (B3); `WARNING: drivers/clk/clk.c:1047/1188 at clk_core_unprepare/disable` + `Call trace` — spurious WARNING'и DSI PLL из-за нашего патча reparent-orphans (описано в его комментарии); `Bluetooth: hci0: Frame reassembly failed (-84)`; `regulatory prevented using AP config, downgraded` (клиент не задаёт страну); journald «IP firewalling» — всё беньигн. **Свежий базлайн: `docs/baseline-2026-10-18.txt` + `-dmesg.txt`, сборка — `tools/collect-baseline.sh`** (теперь в репо, а не в /tmp).
- **Regulatory db (2026-10-18)**: cfg80211 грузит `regulatory.db` **до switch_root** — файл обязан быть в initramfs, иначе `Direct firmware load for regulatory.db failed: -2` и домен не применяется. `tools/fetch-firmware.sh` теперь кладёт `regulatory.db`+`.p7s` из host-пакета wireless-regdb в `initramfs/lib/firmware/`; проверено: `iw reg get` отдаёт `country CN: DFS-FCC`.
- **Baseline-срез**: `docs/baseline-2026-10-17.txt` + `-dmesg.txt` (0 warn/err), скрипт сбора `/tmp/collect-baseline.sh` — прогонять после правок и диффать. Эталон: SIM отсутствует (sim-missing — НОРМА), pulseaudio только auto_null.
- **Сеть = NetworkManager**: NM управляет ВСЕМ (wlan0 + qrtr0-модем). Профили — netplan: `/etc/netplan/90-NM-wifi.yaml` (Xiaomi_E4C4+psk), `90-NM-tele2.yaml` (APN internet.tele2.ru). `rmnet_ipa0` unmanaged (сырой транспорт). NM+ath10k зависаний НЕТ — ранние hang'и были артефактом UFS-коррупции. QMI: `qmicli -d qrtr://0`. SIM: `uim-provision.service` каждый бут ждёт USIM-приложение, приводит карту в **logical slot 1** (data-подписка) и биндит primary GW (`--uim-change-provisioning-session ...slot=N,aid=<AID>`). Quirk: MM 1.25.95 SEGV если `qmapmux0.0` уже есть при коннекте — **автоматизировано 2026-10-18**: `mm-qmapmux-cleanup.sh` + drop-in `ModemManager.service.d/10-qmapmux-cleanup.conf` (`ExecStartPre`) удаляет осиротевшие `qmapmux*` перед каждым (пере)запуском MM (линк в этот момент может быть только stale — соединением владеет MM). Проверено на фейковых линках (bridge с именем qmapmux0.0/1.0 — удаляются); сам SEGV без SIM не воспроизвести. ModemManager/NM НЕ маскировать.
- **DSD data-подписка (главная грабля, 2026-10-11)**: если переставлять SIM между слотами, модем может оставить data-подписку на пустой подписке → регистрация/голос идут, а bearer падает `cm error: no-service` (симптом: `state: registered`, PS attached, capability=1, но коннект не идёт ни через NM, ни через MM, ни QMI). **libqmi не умеет её ни читать, ни задавать** — из mainline не лечится. **Лечение: один раз загрузиться в Android с этой SIM** — RIL выставляет подписку, после этого она персистентна (проверено: ребут в Ubuntu → `state: connected` сам). Слоты: `mmcli -m 0 --set-primary-sim-slot=N` (надёжно), `qmicli --uim-switch-slot` — NoEffect/Internal и маппинг не персистится.
- **Не трогать `--dms-set-operating-mode=offline`** на этом модеме: застревает в offline (`InvalidTransition` на online), не отпускает ни рестартом remoteproc, ни `--dms-reset` — только холодный ребут. `--wds-create-profile` пишет профили в EFS модема (чистить `--wds-delete-profile=3gpp,N`).
- **qseecom allowlist**: правка в `out/src/linux/drivers/firmware/qcom/qcom_scm.c` (не в патче пока — `regen-patch.sh` при следующей регенерации).
- **ath10k board data**: `qcom-firmware-stage.sh` раньше линковал сырой `bdwlan.bin` как `board-2.bin` → «invalid board magic» (api2 ждёт контейнер, не голый BDF). Правильный контейнер собран из стоковых BDF (43 записи, `variant=Xiaomi_fog` = `bd3qvdfu.bin`, сток: `ro.wlan.bdf=bd3qvdfu.bin`, чип TSMC) — зашит в релизный `redmi10c-firmware.tar.zst`. Скрипт теперь: `board.bin`(api1)→`bd3qvdfu.bin` с раздела, `board-2.bin` — файл из `/usr/lib/firmware` (не шадоуить).
- **mcfg.tmp (tqftpserv)**: НЕ подавать сюда сырой MBN! Проверено: `mcfg.tmp` = tele2 `mcfg_sw.mbn` → модем грузит его как конфиг, регистрация ломается (`not-registered-searching`, `nas-network-scan` → Internal). Пустой/отсутствующий `mcfg.tmp` — правильно: модем берёт конфиг из своего PDC-стора. tqftpserv раздаёт из **`/lib/firmware`** (не из `/var/lib/tqftpserv`!). `lctoem.tmp` в стоке нет — шум безвреден.
- **Автовыбор оператора — уже работает**: в PDC модема 25 software-конфигов (все из `/vendor/firmware_mnt/image/modem_pr/mcfg/configs/mcfg_sw`, туда же `mcfg_hw/generic/common/divar/la/{7+7_mode/sr_dsds,ss}`). Модем **сам** активирует нужный по SIM (`qmicli --pdc-list-configs=software` → `tele2_russia` Active). Ничего инжектить не надо.
- **FTS-прошивка**: `focaltech_ts_fw_xinli.bin` в rootfs идентична стоковой (131072 B, md5 ae868b7…) — «boot-id CRC fail» это драйверная особенность панели, не missing firmware.
- **Слот 2 SIM — РАБОТАЕТ (обновлено 2026-12-01)**: старый вывод «slot 2 data unsupported» устарел. Причина прошлых `cm error: no-service` — provisioning слота 2 как secondary и/или power-off слота. Сейчас `uim-provision.sh` включает **оба** слота, находит USIM в любом слоте и биндит **primary-gw-provisioning на фактический слот**. Проверено: SIM в слоте 2 → `Primary GW slot 2`, cold boot, `qmapmux0.0`, ping 0 %, HTTP 200. Историческая справка (2026-10-11): registration/voice/SMS в слоте 2 шли, data с secondary/DSD падал; Android RIL держит activeDataSubId в NV, libqmi DSD этого не умеет — но для primary GW это больше не блокер.
- **Без SIM — без циклов (2026-12-02):** модем в no-SIM состоянии повторяет
  UIM-индикацию каждые ~5 с; `uim-hotplug` перезапускал MM по кругу, а
  `rain-modem-enable` — каждые 30 с. Теперь hotplug сравнивает реальную подпись
  слотов (`/run/uim-hotplug.last`) и не трогает MM, когда карты нет; modem-enable
  выходит сразу, если `qmicli --uim-get-slot-status` не видит `Card status:
  present`. Проверено: 70+ с без единого restart, MM/таймеры активны, лог тихий.
- **Hot-swap SIM (слот 1) — проверено физически**: `uim-hotplug.service` + `/usr/local/sbin/uim-hotplug.sh` слушают `qmicli --uim-monitor-slot-status` и на каждое изменение статуса слота перезапускают `uim-provision.sh` + `systemctl --no-block try-restart ModemManager`. Вынул/вставил SIM на ходу (слот 1) → в логе `slot status changed` → `USIM bound (slot 1)` → через ~минуту MM `connected`, NM `tele2 activated`, LTE-пинг OK. Без ребута.
- **Data-подписка модема** — **уточнено 2026-12-01**: при **primary-gw-provisioning на фактический слот** data работает и в слоте 2, без предварительного Android. Старые симптомы `no-service` после переноса SIM относились к secondary-GW/power-off варианту. Android по-прежнему хранит `activeDataSubId` в NV, но для primary GW он не нужен. `mmcli -m 0 --set-primary-sim-slot=N` / `qmicli --uim-switch-slot` остаются для ручного маппинга.
- **Дубли профиля rain-cellular (2026-12-02):** netplan хранит NM-профили как
  `/etc/netplan/90-NM-<uuid>.yaml`; накопились 3 профиля `rain-cellular` с разными
  UUID (ранние запуски создавали заново). `nmcli modify/up` по имени становится
  неоднозначным. В `rain-cellular.sh` добавлена дедупликация: остаётся активный
  (или первый), остальные `nmcli connection delete uuid`; проверено искусственным
  дублем — удалён за 2 с. В образе лишних YAML нет, профиль создаётся таймером.
- **APN для всех операторов (2026-12-01):** `mobile-broadband-provider-info` +
  `rain-apn.py` (MCC/MNC → APN) + `rain-cellular.timer` (20 с): профиль
  `rain-cellular` создаётся/обновляется и поднимается. Статический
  `90-NM-tele2.yaml` **удалён**; lookup проверен для Tele2/MTS/Мегафон/Билайн.
  Cold boot с динамическим профилем ~111 с; watchdog проверяет реальный IPv4
  на `qmap` и перезапускает NetworkManager при залипшем bearer.
- **PDC/carrier configs — уточнено 2026-12-02:** все **312** `mcfg_sw.mbn`
  находятся **в разделе модема** `modem_a` (`/image/modem_pr/mcfg/configs`), а не
  только в `/lib/firmware`. PDC-store (25: SEA/APAC + `tele2_russia`) — это кэш
  **активированных** конфигов, а не предел поддержки. Загрузка software-конфига
  через QMI на этой прошивке не работает: последний чанк `Load Config` даёт
  `BundlingNotSupported` при любом chunk size (1–8 КБ и whole-file). Это не баг
  libqmi: `tools/pdc-load.c` (libqmi + libqrtr) воспроизводит; `qmicli 1.38`
  вообще падает в `g_free` на `GMappedFile`. Если послать файл как
  **PLATFORM (0)** — загрузка проходит, но это другой тип (platform-store);
  эксперимент удалён. `mcfg.tmp` подавать не надо (сырой ELF ломает
  регистрацию). Tele2 активируется сам; других операторов надо проверить с SIM.
  **Следствие: APN — для всех, carrier-конфиг модем выбирает сам из своего
  раздела; PDC-load не нужен.**
- **PDC: активация/деактивация проверена (2026-12-03):** `qmicli
  --pdc-activate-config` переключает существующие software-конфиги:
  `YTL_Commercial` → Active, затем `tele2_russia` → Active; Tele2 в слоте 2
  поднял LTE (`qmapmux0.0` 10.122.102.54, ping 0 %). Load новых конфигов
  по-прежнему `BundlingNotSupported` (firmware), platform-load — другой тип.
  Другой оператор — нужна SIM.
- **Захват QMI на Android** (для таких расследований): `setprop persist.vendor.radio.adb_log_on 1` → **ребут** (проп читается при старте радио) → `adb logcat -b radio RILQ:V RILJ:V '*:S'` (qcril-трейс). Проверено: при hot-swap SIM Android шлёт только UIM-активацию подписки (`qcril_qmi_prov_activate_deactivate_app: Activate sub: slot N`, для слота 2 — `session_type 2`), никаких DMS/slot-mapping команд нет. Готовый лог: `/mnt/128/qmi_capture_simslot.log`.
- **BT-аудио (A2DP) — работает, 2026-10-11**: причина, по которой sink не появлялся — `--disallow-module-loading` в `pulseaudio.service`: `module-bluez5-discover` грузит `module-bluez5-device` **динамически** при подключении ушей, а флаг это блокирует (`Failed to load module for device /org/bluez/hci0/dev_...`). Плюс конфликт двух инстансов PA (системный из overlay и юзерский `user@1000`, который поднимал `rain-bt-start.sh`) — дрались за BlueZ-профили. Исправлено: флаг убран, `pulseaudio.service` enabled, `rain-bt-start.sh` поднимает системный PA. Проверено: `bluez_sink.*.a2dp_sink` RUNNING, кодек SBC, музыка играет (`paplay --device=bluez_sink.<mac>.a2dp_sink file.mp3`, `PULSE_SERVER=unix:/var/run/pulse/native`). 
- **PulseAudio + UCM (2026-12-02):** PA не поднимала карту (`Failed to find a
  working profile`) — `module-alsa-card` пробует открыть PCM до `_enadev`, а на
  этой карте `hw:0,0` открывается только после Speaker-route. Лечение: команды
  `SectionDevice."Speaker".EnableSequence` продублированы в
  `SectionVerb.EnableSequence` файла `HiFi.conf` (verb set делает PCM
  открываемым). Проверено: появился `alsa_card.platform-sound` и sink
  `alsa_output.platform-sound.HiFi__Speaker__sink`, `paplay` играет. Для earpiece
  UCM-верб по-прежнему переключает маршрут.
  **Не дёргать `rain-ucm` вручную, пока PA владеет картой**: смена verb'а под
  работающим PA вешает sink (`paplay` таймаутит) — лечится
  `systemctl restart pulseaudio`. `rain-ucm` — для случая без PA / отладки.
  Тем же приёмом (device EnableSequence → verb EnableSequence) в `Mic.conf` и
  `Earpiece.conf` получены PA-профили **Mic** (source) и **Earpiece** (sink):
  `pactl set-card-profile 0 Mic|HiFi|Earpiece`. Захват через PA проверен
  (parecord: RMS 52, 90.9 % ненулевых).
- **Два PulseAudio (2026-12-02):** в свежем rootfs снова был включён
  **user**-инстанс (`/etc/systemd/user/default.target.wants/pulseaudio.service`),
  он второй раз регистрировал BlueZ-профили (`UUID already registered`) и дрался
  с системным PA. Исправлено: `systemctl --global disable pulseaudio.service
  pulseaudio.socket` (в `build-rootfs.sh`), остаётся только system PA
  (`pulse`, `auth-anonymous=1`, `PULSE_SERVER=/var/run/pulse/native`).
  Проверено: звук играет, `module-bluez5` загружен один раз.
- **SAR ADUX1050 (2026-12-03):** реестр сейчас отдаёт его как **`proximity`** (`adux1050_0.proximity`), поэтому `ssccli --sensor sar` → `No 'sar' sensor available`, а `--sensor proximity` стабильно `FAR` (закрытие верха спереди/сзади NEAR не даёт). QMI SAR RF при этом рабочий: `--sar-rf-get-state` = 0, `--sar-rf-set-state` есть. Чтобы добить — выбрать ADUX1050 по UID/raw (libssc), снять порог NEAR/FAR и гнать в QMI SAR RF. Старое (2026-12-02): в SSC найден как `data_type=sar`
  («SAR ADUX1050», vendor analog_devices_inc); libssc его не знал. Добавлен
  `ssccli --sensor sar` (патч `patches/libssc-sar.patch`): сенсор открывается,
  в on-change режиме при поднесении руки приходят `msg_id=1025` —
  `sns_std_sensor_event` с **5 raw float** (ёмкость электродов), значения
  меняются с сотен до десятков тысяч. Прошивка **не шлёт `sns_sar_event`
  (769/1031)**, т.е. готового NEAR/FAR нет — классификацию надо делать порогом
  по raw-данным. В покое событий нет (on-change).
- **NFC без neard (2026-12-02):** после загрузки `nfc0` **soft-blocked**
  (`rfkill list`), поэтому raw-клиент не мог поднять устройство
  (`DEV_UP -132`, `START_POLL -19`). Добавлен `rain-nfc-unblock.service`
  (`rfkill unblock nfc`, enabled) — чтение работает сразу. Проверено:
  `nfc-mfdump dump` читает MIFARE Classic 1K (UID 1dba061b010003, 16 секторов,
  сектора 0–1 с данными, остальные нули).
- **NFC запись — работает (2026-12-02):** как в стоковом HAL, запись состоит
  из двух шагов: (1) NCI ext command `00 00 03 10 A0 <block>` (NxpMfcReader::
  AuthForWrite), (2) data frame `10 <16 байт>` через AF_NFC. В Linux нет
  userspace-пути для NCI-команд, поэтому в `nxp-nci/core.c` добавлен debugfs
  `/sys/kernel/debug/nxp_nci_auth_write` (пишешь один байт = block), а в i2c.c —
  однократный drop ответа, чтобы NCI core не принял его за CORE_RESET. Ответ на
  запись — 218-байтный `00 40 ...` (это успех, не ошибка). Проверено:
  `nfc-mfdump write 8 ...` пишет и читает обратно; все 47 data-блоков
  занулены (формат), block 0 и trailer'ы с ключами не тронуты.
- **USB-C — DRP + OTG, host проверен (2026-12-03):** `connector`
  `dual`/`dual`, `try-power-role=sink`; WUSB3801 (`0x60`, `CTRL0=0x24`)
  видит кабель (`STAT 0x04=0x88`). SMB1351: регулятор `smb1351-otg`
  (`0x32 bit0`), `wusb3801` → `usb-role-switch` DWC3. В `dwc3-qcom-legacy`
  добавлен `pre_set_role`: на host сбрасывает QSCRATCH
  `UTMI_OTG_VBUS_VALID|SW_SESSVLD_SEL|LANE0_PWR_PRESENT` (без этого порт
  ресетил устройство каждые ~2 с). Включены `USB_XHCI_HCD/PLATFORM`,
  `USB_HID`, `HID_MULTITOUCH`.
  **Проверено:** с USB-C тач-дисплеем WCH `1a86:e2e3`
  (`USB2IIC_CTP_CONTROL`) → `hid-multitouch`, `event6`, `ABS_MT`-координаты
  и `BTN_TOUCH`; питание — 5 В boost (включается вручную, бит `0x32`).
  **Видео по Type-C невозможно**: у платы нет DP alt-mode, дисплей не
  передаёт видео по C. PD нет (`pd-disable`). Многобайтные чтения WUSB3801
  дают мусор — читать по одному регистру (`0x04` CC status, `0x05` CTRL1).
- **Fuel gauge STATUS (2026-12-02):** бит 0 в SBS `bat_flags` — это **batt_dsg**
  (discharging), а не «charging»; в нашем драйвере он читался наоборот, поэтому
  `bms` рапортовал `Discharging` при заряде, UPower ругался
  `Conflicting charge/discharge state between batteries` и DisplayDevice
  показывал `discharging`. Теперь как в downstream: BIT(0) → DISCHARGING, иначе
  `curr_ua > 0` → CHARGING, иначе NOT_CHARGING. Проверено: оба supply
  `Charging`, upower `charging`, 0 warning'ов.
- **Гигиена dmesg (2026-12-02):** `regulatory.db` не попадал в pivot-initramfs
  (в `fetch-firmware.sh` цикл оставлял `$lib` = `out/build/initramfs/lib`, и файл
  копировался только туда) — теперь копируется в оба дерева, `iw reg get` даёт
  `country CN: DFS-FCC`. Узел `fs15xx@34` (FS1599 не распаян) переведён в
  `status="disabled"` — ушёл `sysfs_warn_dup` + спам i2c retry.
  Ребут в fastboot из Ubuntu: `adb reboot bootloader` иногда молча не срабатывает
  (остаётся Linux); надёжно — `adb shell 'reboot bootloader'` (rc=0, затем
  fastboot в течение ~10 с).
- **Загрузка ускорена (2026-12-02):** `rain-gps.service` больше **не перезапускает
  ModemManager**: проверено, что NMEA продолжает идти, если после LOC-вызовов
  просто заново включить location. Старый `try-restart + sleep 45` держал
  `multi-user.target` (MM в загрузочной транзакции) и сбрасывал bearer —
  userspace до graphical 2:18 → 34 с, общий boot 2:29 → 0:51; после снятия
  `rain-cellular.service` с `multi-user.target` (таймер и так стартует через
  10 с) и добавлены `timeout` в `mmcli`-вызовы таймерных скриптов (сервис,
  зависший на 20–60 с, держит boot-транзакцию открытой — systemd ждёт
  timer-jobs): итог **~51 с** (kernel 10 + userspace 41), graphical через 34 с.
  `rain-gps.timer` перенесён на 90 с после boot. Заодно
  замаскированы `apt-daily*`/`unattended-upgrades` (APT-блокировка ребута и
  мутация rootfs в фоне).
- **Regdomain после resume (2026-12-02):** `rain-wifi-regdom.service`
  (`WantedBy=suspend.target`) восстанавливает страну, если `iw reg get` показывает
  `00`; страна сохраняется таймером `rain-wifi-regdom-save.timer` (60 с после
  boot, затем каждые 5 мин) в `/var/lib/rain-wifi-regdom`, fallback — CN.
  Проверено: после resume `country CN`, файл обновился.
- **Resume + ModemManager (2026-12-02):** после `systemctl suspend` модем
  переживает сон (remoteproc running, QMI `qmicli -d qrtr://0 --dms-get-ids`
  отвечает), но MM может потерять qcom-soc-объект. В `rain-modem-enable.sh`
  добавлен `mmcli --scan-modems`, если `mmcli -L` пуст — объект возвращается
  (`failed sim-missing` без SIM). **С SIM:** скан не помогает — qcom-soc physdev
  теряет порты, поэтому если объект так и не появился, скрипт делает
  `systemctl restart ModemManager` и ждёт до 20 с. Проверено с Tele2 в слоте 2:
  после resume таймер (30 с) перезапустил MM, модем поднялся, `qmapmux0.0`
  вернулся с тем же IP за ~36 с, ping 0 %, HTTP 200; `regdom` восстановился в CN.
- **Suspend/resume (2026-10-11)**: поддерживается только `s2idle` (`/sys/power/mem_sleep` = `[s2idle]`, deep нет). **С включённым Bluetooth suspend работает через шим** (2026-10-18): `rain-bt-suspend.service` (Before=sleep.target) отвязывает serdev перед сном, `rain-bt-resume.service` привязывает обратно; без шима было:: `hci_uart_qca serial0-0: PM: dpm_run_callback(): qca_suspend returns -110` → `PM: Some devices failed to suspend` → ядро отменяет сон. С **выключенным BT сон уходит и просыпается штатно** (проверено, пробуждение кнопкой Power). Нюанс (исправлено 2026-10-18): USB-гаджет (adb) после resume не возвращался — `adb` оставался `offline` до перезагрузки. Причина: контроллер DWC3/PHY переинициализируется, FunctionFS-эндпоинты пропадают, а `adbd` их сам не переоткрывает. Фикс — `usb-adb-resume.service` (действие `resume` в `usb-adb-gadget.sh`: unbind → restart adbd → bind), проверено кнопкой Power. Ещё два нюанса resume: (1) ADSP падал и перезапускался remoteproc'ом — **root-caused 2026-10-18: виновата удерживаемая fastrpc-сессия** (`hexagonrpcd`), а не питание и не отсутствие `subsys_notif`; лечится `rain-sensor-suspend.service` (гасит hexagonrpcd до сна) — после этого ADSP переживает resume и шквал ошибок исчезает; прежняя гипотеза про `subsys_notif`/LPI-рельсы не подтвердилась (у rpmpd-индексов LPI на этой платформе вообще неверные RPM-ресурсы, см. комментарий в `sm6225.dtsi`); (2) опрос зарядника/гейджа лез в i2c во время сна (`Transfer while suspended`) — переведён на `system_freezable_wq`. (3) Сенсоры после resume мертвы: краш `sensor_process` на DSP рвёт fastrpc (`Broken pipe`), оба `hexagonrpcd` деактивируются — лечится `rain-sensor-resume.service` (перезапуск rootpd/sensorspd после пробуждения). Все resume-хуки висят на `suspend.target`.
- **ADSP/sensors — корневой баг найден (2026-10-11)**: `rain-stable-boot.sh` глушил **все** remoteproc'и в цикле (`echo stop > /sys/class/remoteproc/remoteproc*/state`), включая **ADSP** (remoteproc1). Модем потом поднимал `qcom-modem-start`, а ADSP — никто, и он оставался `offline`. Из-за этого: (1) не работали сенсоры (нет `/dev/fastrpc-adsp`), (2) на PDR-индикации ADSP падало ядро в `clk_q6dsp_prepare` (NULL-deref). Исправлено: скрипт глушит **только модем** (`[ "$(cat $RP/name)" = modem ] || continue`). Плюс защита в ядре (в `kernel.patch`). После этого ADSP `running`, `/dev/fastrpc-adsp` появляется, сенсоры работают.
- **CSI mux gpio66/67 — 2026-10-18**: стоковый DT заявляет `cam_sensor_csi_mux_oe_*` на gpio66 и `cam_sensor_csi_mux_sel_*` на gpio67 (gpio-outputs; sleep-стейты тянут обе линии в low). Для OV02B1B в стоке gpio66 помечен как `CAM_CUSTOM2`. Пины безопасны для чтения/записи, поэтому были сняты с резерва и заведены как gpio-hog'и (`output-low`, затем `output-high` для gpio66; gpio67 low/high). Через `fastboot boot` и полную Ubuntu-сборку проверены оба варианта: система загружается без ребута, но `STREAMON` на `/dev/video0` всё равно возвращает `-EPIPE` (`qcom-camss: Failed to start media pipeline: -32`). Статические уровни на gpio66/67 проблему не решают — EPIPE уходит в CAMSS/форматы/пайплайн, а не в отсутствие мультиплексора. Пины возвращены в `reserved_gpios`, пока не будет отдельной сессии с CAMSS.
- **gpio19/83/100 — 2026-10-18**: оставшиеся device-connected reserved-пины сняты с резерва. Вендор заявляет: gpio19 = `cam_sensor_rear1_reset` (reset 4-й камеры, модуля в Linux DT нет), gpio83 = `msm_gpio_83` (input pull-down, потребитель неизвестен), gpio100 = `msm_gpio_100`/`_output_high` (generic output). Проверено через `fastboot boot`: все читаются штатно без ребута — `gpio19: in low`, `gpio83: in low no pull`, `gpio100: out high` (держит неизвестную цепь включённой — намеренно не трогаем, принудительный low мог бы её погасить). Прошито в `boot_b`. Итог по device-пинам: 25/107 (ant), 66/67 (CSI mux — проверены, вернули), 68 (flash LED), 83/84/88/100 — сняты с резерва; 19 — тоже снят, хотя модуля под него нет.
- **Flash LED gpio68 — 2026-10-18**: пин снят с резерва, добавлен `white:flash` gpio-led (`&tlmm 68`, GPIO_ACTIVE_HIGH, `linux,default-trigger = "none"`). В stock DT это `cam_flash_torch_*` на gpio68 = flash_en (строб 800мА), а gpio85 = flash_now (torch 400мА). Проверено через `fastboot boot`: система загрузилась, `white:flash` появился, `gpio68: out low` по дефолту, запись 1 в brightness поднимает `gpio68: out high`. Прошито в `boot_b`. В стоковом драйвере torch = `en:0/now:1` (gpio68=LOW, gpio85=HIGH), flash = `en:1/now:1`.
- **SMB1351 interrupt (gpio84) — 2026-10-18**: пин снят с резерва, стейт `smb1351_int_default` (gpio + bias-pull-up + input-enable) применён к узлу, и **реальный IRQ поднят** через `interrupt-parent = <&tlmm>` + `interrupts = <84 IRQ_TYPE_EDGE_FALLING>` (паттерн wusb3801: маппинг идёт через TLMM irqchip, минуя gpiolib → не конфликтует с pinctrl-стейтом). В логе `smb1351 IRQ 115`, в `/proc/interrupts` — `msmgpio 84 Edge smb1351-int`. Драйвер в IRQ-хендлере лишь будит poll_work (`mod_delayed_work(0)`), I2C по-прежнему только в freezable-wq. Провалившийся путь для истории: `irq-gpios` → double-claim с pinctrl (как у mmc/cd-gpios), а `interrupts = <&tlmm N ...>` с phandle внутри — неверный синтаксис (3-ячеечный specifier трактует phandle как interrupt number).
- **SD card-detect (gpio88) — 2026-10-18**: пин снят с резерва, `cd-gpios = <&tlmm 88 GPIO_ACTIVE_HIGH>` — **полярность активная-высокая** (вопреки обычной практике: при вставленной карте линия `high`). Проверено через `fastboot boot`: `Got CD GPIO`, `mmcblk0 14.5G`, polling убран. Грабли: стейт `sdc2_cd_default` **нельзя** ставить в `pinctrl-0` — mmc забирает пин как GPIO, и pinctrl-стейт падает с `-EINVAL` (`pin GPIO_88 already requested by 4784000.mmc`), после чего sdhci_msm не пробивается вообще. Подтяжка (bias-pull-up из вендорского `cd_on`) пока не применяется — хот-плаг (извлечение карты) надо проверить физически.
- **`reserved_gpios` — это перестраховка, а не правда железа (2026-10-18)**: список в `pinctrl-khaje.c` собирался на раннем bring-up (базовая инициализация вешала шину), но **пин, которому сразу задан правильный режим, работает** — так было с камерой и модемом. Проверка: `pinmux-pins`/`pinconf-pins` обходят все пины без зависания; gpio25 (ant_div_check) и gpio107 (ant_check) заведены как `gpio-keys`-свитчи и читаются (`in low`). **Вывод: остальные «reserved» пины стоит перепроверять тем же способом** (рантайм-дамп → DT-нода с правильным pinctrl-state), прежде чем считать их недоступными. Ручной `stop`/`start` ADSP — небезопасная операция, для проверок лучше resume/краш.
- **WARNING `Enabling unprepared LPASS_*_MCLK` на PDR-пути — root-caused 2026-10-18**: источник — **наш же патч в `drivers/clk/clk.c`** (`clk_core_reparent_orphans_nolock`): при reparent'е orphan'а он делает `clk_core_enable(parent)`, не подготовив родителя, а orphan мог быть включён ещё когда родитель не был зарегистрирован (prepare тогда провалился). Пробная правка (подготовить родителя перед enable) убрала WARNING (проверено: 0 срабатываний после перезапуска ADSP), **но ручной `stop`/`start` ADSP после неё повесил систему** (до неё проходил) — правка трогает ядро клоков, поэтому **откачена**. Правильное направление: зеркалить пропагацию на unprepare/disable (чтобы счётчики родителя не оставались задранными) — делать аккуратно, отдельным заходом. Ручной stop/start ADSP — **небезопасная операция**, для проверок лучше пользоваться resume/крашем, а не ручным остановом. **Kernel-side фикса для этого нет**: у `fastrpc` и `qcom_q6v5_pas` PM-хуков нет вообще, а механизма уведомления DSP о сне (`subsys_notif`) в mainline не существует — userspace-хук (гасить `hexagonrpcd` до сна) и есть правильное решение, портировать нечего.
- **Сенсоры в приложения (2026-10-18)**: ядерных IIO у сенсоров нет (они на шине ADSP), поэтому написан мост `/usr/local/sbin/rain-sensor-bridge.py` (`rain-sensor-bridge.service`): тянет `ssccli --sensor accelerometer|light` и публикует на system-bus интерфейс `net.hadess.SensorProxy` (`AccelerometerOrientation`, `LightLevel`, `Claim*`) — тот же, что даёт iio-sensor-proxy. Нужна DBus-политика `net.hadess.SensorProxy.conf` (иначе AccessDenied на own). Грабли python-dbus: объект `BusName` надо держать ссылкой, иначе имя освобождается. Ориентация применяет коррекцию осей 180° вокруг Z (firmware отдаёт нулевую матрицу) — проверить физическим наклоном.
- **Сенсоры (SSC/hexagonrpcd)**: `sensors-setup.service` (реестр с `persist` → `/usr/share/qcom/sm6225/Xiaomi/rain`, socinfo, `modprobe fastrpc`), `hexagonrpcd-adsp-rootpd` + `hexagonrpcd-adsp-sensorspd` (`-R /usr/share/qcom/sm6225/Xiaomi/rain`, `LD_LIBRARY_PATH=/usr/lib/musl`, юзер `fastrpc`), udev `10-fastrpc.rules` (owner fastrpc) + `90-accel-mount.rules`. Бинари/либы — musl-сборки из pmOS, лежат в релизном тарболе (`sensors/`, fetch-firmware.sh). **Важно**: musl-загрузчик `/usr/lib/ld-musl-aarch64.so.1` ставить с правами **755** (с 644 — `status=203/EXEC`). Чтение: `LD_LIBRARY_PATH=/usr/lib/musl ssccli --sensor accelerometer|light|proximity`. Аксель: X=9.8, свет ~69 Lux, proximity FAR. Фирмварь отдаёт all-zero mount matrix → оси повёрнуты (лечится `ACCEL_MOUNT_MATRIX` для iio-sensor-proxy).
- **GPS/GNSS — работает (2026-10-11)**: GNSS-движок живёт **в модеме** и доступен через **QMI LOC/PDS** (QRTR service 16, `qmicli --loc-*`). Ядерного драйвера нет и не нужно. Путь: модем → **ModemManager Location** (capabilities `3gpp-lac-ci, gps-raw, gps-nmea, agps-msa, agps-msb`) → **`gnss-share`** (`device_driver="mm"`, `/etc/gnss-share.conf`) → NMEA на `/var/run/gnss-share.sock` для geoclue/приложений. `rain-gps.service` (`rain-gps-start.sh`) на загрузке включает `gps-nmea`+`gps-raw` у MM (Location надо включать явно; `gnss-share` сам ставит только refresh rate). Грабли: `gnss-share` требует группу **`geoclue`** (иначе `status=1`); `gnss-share` конфликтует с `gpsd` (ставить только его); qmicli даёт **одну** LOC-операцию за вызов (start+follow вместе нельзя). Работает **без SIM** (standalone). Фикс требует обзора неба — в помещении приходят только `$GPGSV` (~10 спутников, 34–39 dBHz), позиции нет. Проверка: `mmcli -m 0 --location-get`, чтение сокета (python/`socat`).
- **GNSS: почему A-GPS не работает в mainline (2026-10-11)**. Стоковый vendor достаётся из `super.img` (LP-метаданные: geometry@0x1000, header@0x3000, таблицы **после** заголовка; `vendor_a` offset=**7119831040** size=920.7 MiB — ошибка в 1 МиБ даёт мусор вместо ext4). Стоковый `/vendor/etc/gps.conf`: `CAPABILITIES=0x17` (MSA|MSB|SCHEDULING|ON_DEMAND_TIME), `LPP_PROFILE=3`, `A_GLONASS_POS_PROTOCOL_SELECT=0xf`, `SUPL_VER=0x20000`, `XTRA_*` + `NTP_SERVER=time.xtracloud.net`, **`AGPS_CONFIG_INJECT=1`** (HAL инжектит бандл A-GPS-конфига в модем через QMI), `RF_LOSS_*` для GPS L1/L5, GLO, BDS/B2A, GAL/E5, NavIC → движок поддерживает эти созвездия/диапазоны. `izat.conf`: `xtra-daemon` ENABLED, `lowi-server`, `xtwifi-*`, `SUPL_WIFI=BASIC`, NLP=Google. **Созвездий в конфигах нет** — их ставит дефолт прошивки или HAL через QMI. Поэтому MM (`--location-set-supl-server`, `--location-enable-agps-msa`) модем отвергает («Failed to receive operation mode indication», режим остаётся `standalone`), а инъекция орбит — «unsupported». Копии конфигов: `/mnt/931/LIneageOS/los24/vendor/xiaomi/fog/proprietary/vendor/etc/gps.conf` и `izat.conf`; HAL — `/mnt/931/LIneageOS/los24/hardware/qcom/sm7250/gps` (+ `sm8150/gps`), `libloc_api_v02.so` (в нём есть `setConstellationControl`, `configConstellationMultiBand`, строки `QMI_LOC_SET_*` — оттуда можно достать ID/TLV, если понадобится raw QMI). Чтобы включить A-GPS/созвездия — нужен кастомный QMI LOC-клиент, повторяющий HAL (Set Operation Mode + Set Server + Set Protocol Config + Set GNSS Constellation + Inject Predicted Orbits).
- **A-GPS из mainline — `rain-loc-tool` (2026-10-11)**: MM не умеет то, что делает вендорский HAL: он ждёт **индикации**, которых эта прошивка не шлёт (`--location-set-supl-server` → таймаут, `--location-enable-agps-msa` → «Failed to receive operation mode indication», inject → «unsupported»). Но обычные QMI-**ответы** проходят: `rootfs/tools/rain-loc-tool.c` (собирается в `build-rootfs.sh` → `/usr/local/bin/rain-loc-tool`) вызывает libqmi напрямую и применяет бандл: `time` (инъекция UTC — **критично**: без неё движок остаётся в measurement-режиме: `$GPGSV` с пустыми PRN и без `$GPGGA`; после неё появляются `$GPGGA`/`$GPGSA`), `orbits` (XTRA — `--loc-get-predicted-orbits-data-validity` показывает 168 ч), `server` (SUPL), `mode msb|msa`. `rain-gps.service` применяет всё на загрузке: модем → конфиг → перезапуск MM (LOC-вызовы глушат NMEA-сессию MM) → включение `gps-nmea/raw/3gpp`. Сборка требует `gcc libqmi-glib-dev pkg-config` (пуржатся после компиляции). Фикс всё равно требует обзора неба: за стеклом ~10 SV при 30–39 dBHz, `$GPGGA` с fix quality 0.
- **GPS: фикса нет даже с полным A-GPS (2026-10-11)**. После применения всего бандла (`rain-loc-tool`: время + SUPL + MSB + XTRA) движок переходит в режим решения — идут `$GPGGA`/`$GPGSA` (192 GGA за 200 с), но **`$GPGSA,A,1,,,,…` пустой**: ни одного отслеживаемого SV, а `$GPGSV` приходит **без PRN/elev/azim — только SNR** (30–41 dBHz). То есть движок видит энергию в диапазоне, но не трекает спутники → похоже на приёмный тракт (антенна/LNA), а не на конфиг. Диагностика: сверить с Android на том же месте (если Android фиксится — в mainline не хватает чего-то из HAL-цепочки, если нет — условия приёма). Остальное в GPS работает: 3GPP-сота, MM Location, `gnss-share`, A-GPS-бандл применяется.
- **GNSS: причина — глушилки, не железо (2026-12-03):** проверено в центре
  Москвы, 29/30 этаж (максимальный обзор): `$GPGSV` идёт с SNR 22–29 dBHz, но
  PRN/elev/azim пустые, `$GPGGA` quality 0, `$GPGSA` пустой,
  `--loc-get-gnss-sv-info` таймаутит. Стек при этом полностью рабочий:
  A-GPS (time/SUPL/MSB/XTRA), MM Location, `gnss-share`, `gnss-keepalive`,
  NMEA непрерывен. Это **environment** (глушилки/спуфинг), а не software gap.
  Фильтрация «спутники vs глушилки» — отдельная задача (C/N0, Doppler, AGC,
  консистентность; NMEA-фильтр только детектит, фикс не восстановит).
- **`gnss-keepalive` — обязателен (2026-10-11)**: `gnss-share` **глушит приёмник, когда отключается последний клиент** — поэтому `mmcli -m 0 --location-get` после первого чтения отдаёт пустоту (NMEA перестаёт поступать), и фикс, которому нужны минуты непрерывного трекинга, не может состояться. `gnss-keepalive.service` (`/usr/local/sbin/gnss-keepalive`) держит сокет открытым постоянно и пишет NMEA в `/var/log/gnss-nmea.log`. Проверено: с ним MM отдаёт NMEA непрерывно. Фикса всё равно нет: после 5 мин непрерывного трекинга `$GPGSA` пустой (ни одного SV), `$GPGSV` без PRN (только SNR 37–41) → движок в acquisition и не захватывает спутники. Остаётся либо условия приёма (стекло), либо созвездия: `Set GNSS Constellation` в libqmi **не реализован** (ни в .so, ни в заголовках), нужен сырой QMI.
- Известные мелочи: `hci0 Frame reassembly failed` — безвредный шум; `fastboot`+`upower`+`fake-hwclock` поставлены в rootfs.

- **Отпечаток (2026-12-06):** vendor HAL полностью работает в mainline
  (init=0, capture, enroll 12 шагов), шаблон доставляется в TA
  (`0x1c`, 94208 Б, id `0x7f98b44f`), но TA его игнорирует:
  `fp_storage_normal_style`/`use_extern_template_buf` = 0, `AUTH_STEP`
  = `-1023`. Keymaster64 найден как built-in (`app_id=1`), ключ и
  `0x30 SET_KEY_DATA` доставляются, но storage не включают. Параметры
  загрузки TA (`mdt_len`) TZ отвергает (`-22`); принимается только
  плоский образ с `mdt_len=0`. Остался TEE-storage; AP/HAL-слой закрыт.
  Userspace-путь: `tools/hal-port/sileadrun.cpp` (захват 64×64 через
  shim/memfd) и `tools/hal-port/fp-match.py` (NCC ±8 px, enroll/verify).
  Захват структурно работает, но `0x52` отдаёт статичную тестовую
  картинку, `0x23` = `-1001`; live-кадр ещё не получен (HAL auth 0x02
  снимает, но `set_dump_path` файлов не пишет). Детали:
  `docs/FINGERPRINT-STORAGE-PORT.md`, `tools/hal-port/`.
  Если после helper-сессий телефон ушёл в `adb offline` — сброс
  Power+Volume Down → fastboot, затем `set_active a` (Android) или `b`
  (Ubuntu).
- **q6voice / голосовые звонки (2026-12-04):** стек из
  `pulpoff/linux-surya` (7.2.10) в 7.3.5: `q6cvp/q6cvs/q6mvm/`
  `q6voice-common/q6voice/q6voice-dai`, APR-сервисы `0x09/0x0A/0x0B`,
  hostless `VoiceMMode1`, PCM `hw:0,4`. **Downlink проверен живым
  звонком** (собеседник слышен в динамике). **Uplink был молчаливым**;
  найдены три независимые причины: (1) прошивка не отвечает на запрос
  версии CVP (`-524`), поэтому без DT-свойства **`qcom,cvd-v2.3`**
  ядро шло legacy-схемой и не слало TX endpoint format/channel info/
  topology commit; (2) дефолтная TX topology `0x10F71` (SM_ECNS) без
  Xiaomi-калибровки ACDB даёт на дальний конец **тишину** — рабочее
  значение pass-through **`0x10F70` (69488)**, выставляется до открытия
  PCM; (3) uplink-capture шёл на 8 кГц, а `q6cvp.sample_rate=48000`
  (`tx_channels=1`, `mono_channel=FL`) — AFE-порт `TX_CODEC_DMA_TX_3`
  должен работать на **48 кГц, 1 канал** и **реально стартовать до**
  voice-сессии (DSP читает порты при создании vocproc). Добавлены
  `/usr/local/bin/voice_pcm` (hw:0,4 IN+OUT), `/usr/local/bin/voice_uplink`
  (hw:0,0 IN, 1 ch @ q6cvp rate) и `raincall prepare|monitor|dial|
  answer|hangup|status` (rootfs overlay, исходники `tools/call/`).
  MM: опция **`--call=...`**, не `--voice-call` (иначе `no actions
  specified`); состояния в `--voice-list-calls` в скобках. PulseAudio
  на время звонка останавливать. Повторный живой тест uplink ещё
  не делали. Подробно: `docs/CALL.md`.

## Грабли (важно)

- `QCOM_CLK_SMD_RPM` и `SM_GPUCC_6115` обязательны в конфиге — без них всё висит на EPROBE_DEFER.
- Ноде вибратора (gpio36) нельзя давать pinctrl — gpiod/pinctrl дерутся за пин.
- devmem-поки по TLMM на этом чипе вешают шину — использовать `vibtest` (EV_FF ioctl).
- Магнитометра/компаса в железе нет. devinfo slot byte не работает — слоты переключаются через GPT type GUID + UFS boot LUN.
- **i2c-geni SE-DMA на Khaje вешает шину на transfer ≥32 байт.** Любой transfer, где `i2c_get_dma_safe_msg_buf(msg, 32)` возвращает буфер (т.е. `len >= 32`), уходит в SE-DMA и никогда не завершается — задача в D-state, shell мёртв (hung-task). FIFO-путь работает. Лечится property `qcom,no-dma` (`drivers/i2c/busses/i2c-qcom-geni.c`, выставлено на `&i2c1` в `sm6225-xiaomi-fog.dts`). Подробности — `docs/FUEL-GAUGE-SH366101.md`.
- **Fuel gauge SH366101 читает gaugeinfo-блоки (32 B) только через ALTMAC 0x3E → ALTBLOCK 0x40 → ALTCHK 0x60, unseal не нужен**; на i2c1 обязателен `qcom,no-dma` (см. выше). 5 с — SBS, 30 с — блоки; диагностика `cat /d/sh366101/dump`.
- **USB полностью во владении ядра** (проверено холодным бутом 2026-10-18): QSCRATCH `0x4ef8800` — обёртка `usb@4ef8800` (`qcom,sm6115-dwc3`/`qcom,dwc3`) с клоками/ресетом; UTMI-клок выбирается свойством **`qcom,select-utmi-as-pipe-clk`** — **без него первый bind гаджета падает с `dwc3: failed to enable ep0out`** (QSCRATCH_GENERAL_CFG не получает `PIPE_UTMI_CLK_SEL`), и USB не энумерится вообще. HS-PHY оверрайды и `GUSB2PHYCFG0` выдаёт драйвер теми же значениями, что раньше писал userspace — старые `devmem`-пьоки из `pivot-init`/rescue-init удалены как избыточные (в `pivot-init` MMIO больше нет вообще).
- **`fastboot boot` маскирует cold-boot проблемы USB**: ABL оставляет клоки/контроллер включёнными для fastboot, поэтому образ, загруженный через `fastboot boot`, может работать, а тот же образ после `fastboot flash` + холодный ребут — нет. Проверять USB только холодным бутом.
- **Логи Ubuntu-стороны можно читать из rescue**: rescue-init монтирует `cust` и печатает `/var/log/usb-adb-gadget.log`; `pivot-init` умеет писать диагностику в `/dev/kmsg` (попадает в `/var/log/dmesg`). Из Android то же читается через `su -c 'mount -t ext4 -o ro /dev/block/by-name/cust /mnt/cust'`.
- **Консоль rescue = USB ACM**: если `stty`/termios ругается «Inappropriate ioctl» — в `/dev/ttyACM*` лежит обычный файл (создан failed-redirect'ом), удалить; номер порта может съехать на ttyACM1. Надёжнее python-termios, чем `stty -F`.

## UFS на khaje (2026-10-17, проверено стрессом)

- **Стабильная конфигурация: `qcom,disable-runtime-pm` (ahit=0 + pm_runtime_forbid в ufshcd.c), devfreq ВКЛЮЧЁН.** Auto-hibern8 + devfreq вместе = клин очереди (гонка hibern8-exit ↔ scale transition), dd виснет насмерть. По отдельности каждый работает; hibern8 выключен — линк всегда в активном gear, скейлится только core clk (50↔200 МГц).
- `qcom,auto-hibern8-us` — мёртвое свойство, драйвером не парсится.
- Reserved-memory carveouts в sm6225.dtsi (pil_modem/adsp/ipa/gpu/…) обязательны — без них page cache коллидирует с памятью remoteproc'ов (исторический UFS-corruption баг, ветка fix/sm6225-ufs-memory-stability на main).

- **Все три камеры снимают (2026-12-04):** задняя S5KJN1 4080×3072,
  передняя Hi556 2592×1944, depth OV02B1B 1600×1200 — все RAW10, каждая
  на своём маршруте (csiphy0/csid0/vfe0, csiphy2/csid1/vfe1,
  csiphy1/csid2/vfe2). Переключение без ребута: `raincam rear|front|depth`.
  С хоста — `tools/camera/camshot.sh rear|front|depth out.png` (AE-проба
  через `rawstat.py`, затем RAW→PNG: полноразмерный bilinear demosaic +
  gray-world + auto-levels; `AUTO=0` отключает AE).
  Задняя — **SGRBG10** (как и V4L2-формат); ранняя версия с SBGGR10
  давала серый/зелёный цвет. **Задняя: stride 5104 Б/строка**
  (packed 5100) — при непрерывной распаковке каждый 5-й ряд ломается;
  `raw2png.py` принимает `--stride 5104`, `camshot.sh` передаёт его.
  Подробно: `docs/CAMERA.md`.

- **AF/VCM GT9764 — чип живой, mainline не видит (2026-12-04):**
  7-битный адрес **0x0c** (8-битный 0x18) подтверждён Chromatix-бином,
  vendor CCI-логом (`sid 0xc`, DAC 0x02/0x03) и **отсутствием NACK** в
  Android: 61× `irq0:10` (Q0 report), 0× битов 27/28. То есть чип
  исправен и отвечает в Android. В mainline 0x0c NACK при всём
  перепробованном: `cam_vaf` gpio102 high (gpiod и pinctrl
  `output-high/bias-disable`), low→high после питания, WL2866D
  `0x0e=0x0f`/`0x0a` и power-cycle `0x00→0x0a/0x0f`, init строго как в
  DTBO e58 (`0x04=0x4b,0x0e=0x0f`), CCI 100k/400k/1M, задняя камера
  стримит; полный скан 0x08..0x77 на обоих CCI — 0x0c NACK. Стоковая
  последовательность (Chromatix/`CAM-SENSOR`): reset low → WL2866D
  seq13/15 → reset high → MCLK 19.2 → cam_clk; актуатор — cam_vaf
  (dummy) + GPIO102. Точный init из живого CCI-лога:
  `0x00=0`, `0x02=2`, `0x06=0x40`, DAC `0x03`; `0x00=0` добавлен в
  `dw9768_init` (не помогло). Импульс `EN` WL2866D (low→high в probe)
  валит загрузку — откачен. `ro.boot.dtbo_idx=58`, PM8008 в e58 нет.
  Остаётся
  электрика: вход load-switch/VDD/VDDIO VCM (возможно, VDD с PM8008
  L5P, либо GPIO102 коммутирует не тот рейл). Нужен мультиметр на
  VDD/VDDIO или vendor CCI power-trace. Модель DT:
  `vdd-supply=cam_vaf` (2.8 В), `vin-supply=vcm_vin` (1.8 В always-on).
  Подробно: `docs/CAMERA.md`.

- **Задняя камера: AE/AWB (2026-12-03):** S5KJN1 RAW 4080x3072; контролы
  `exposure` 0..4266 и `analogue_gain` 1..64. Дефолт (gain 6, exp 3840)
  даёт mean 75 (очень темно); gain 64/exp 4266 — mean 198, света
  клиппируются. Android-референс RGB 115/114/109; Linux RAW R/G=0.84,
  B/G=0.64 (нужен AWB). Превью: `docs/camera/rear-compare.jpg`,
  `rear-linux.jpg`, `rear-linux-mono.jpg`. EEPROM модуля читается
  (`0-0051`, 16 КБ), в стоке есть `com.qti.tuned.c3q_sunny_s5kjn1_global.bin`,
  XML модуля в vendor-дереве не найден. Осталось: userspace AE/AWB +
  EEPROM/LSC/CCM.

- **Chromatix bins / parser (2026-12-03):** `tools/qti-chromatix-parser`
  (MIT, zero-dependency) парсит `com.qti.sensormodule.*.bin`. Извлечено:
  S5KJN1 — 3 режима, 4080x3072 RAW10 4 lanes, 37 init + 277 mode-регистров;
  OV02B1B depth — 1 lane, `lane_assign=0x0002` (data lane 2), 1600x1200
  RAW10, 30 fps, pclk 66 МГц, **106 init-регистров** (C-header:
  `docs/camera/ov02b1b-vendor-init.h`). В S5KJN1-бине подтверждён
  `actuatorName=gt9764`; узлы `actuatorDriver`/`powerSetting`/
  `EEPROMDriverData` есть, но их структуры парсер пока не декодирует
  (нужна спецификация/расширение). Подробно: `docs/CAMERA-CHROMATIX.md`.

- **Depth OV02B1B — работает 1600×1200 (2026-12-04):** точная вендорская
  init-таблица (70 regs из Android cam_cci) + pre-block page6 `0x21=0/0x2f=1`
  + CSIPHY combo-режим (только lane 2/3, `lane_regs_sm6225_combo_clk3`) дают
  полноценные кадры RAW10 на `/dev/video8` (csiphy1→csid2→vfe2) и `/dev/video0`.
  Две причины прошлого «полукадра» найдены по даташиту (CSP v1.12, карта
  регистров):
  1. `P1:0x6C BINNING_EN` после сброса имеет `vbinning_en=1` → аналоговый
     readout 600 строк. Вендор ни в `cam_cci`-логе, ни в Chromatix-init его
     не пишет. В mode-таблицу добавлено `P1:0x6C=0` — стало 1200 строк
     (CSID-счётчик 1 200 000 → 2 400 000 Б/кадр).
  2. В урезанном 70-регистровом init не хватало аналогового pixel-timing:
     `P1:0x32=0x09` и `P1:0x57..0x5B = 0x0a,0x24,0x20,0x0a,0xff`. Без них
     строки 0..599 читались фиксированным `0x3FF`, 600..1199 — `0x000`.
     Добавлены в `ov02b1b_init_regs` до `0xfe=0x02`. Четыре регистра
     `P0:0x25/0x2A/0x2B/0x3B` по-прежнему НЕ добавлять — ломают стрим.
  Проверено: 923 уникальных кода, mean 153 (сцена), реакция на экспозицию/
  усиление (mean 65.5 → 336.8), превью `docs/camera/depth-linux.png`.
  Живая отладка регистров — через `/dev/i2c-1` (`Qualcomm-CCI`, 0x3c,
  страницы через `0xfd`). После захвата media-граф «busy» до перезагрузки.
  Подробно: `docs/CAMERA-DEPTH.md`.

## Камеры (SM6225 CAMSS/TFE) — bring-up 2026-10-11

Железо (из Android-пропов + стокового dtbo `fdt-stock-fog.dts`):

| Камера | Сенсор | Модуль | CSIPHY | CCI | MCLK / RESET |
|---|---|---|---|---|---|
| Main | Samsung **S5KJN1** (50 МП) | sunny | 0 | m0 | GPIO27 / GPIO18 |
| Front | Hynix **HI-556** (5 МП) | aac | 2 | m1 | GPIO20 / GPIO24 |
| Depth | OmniVision **OV02B1B** (2 МП) | aac | 1 | m1 | GPIO21 / GPIO65 |

- Блоки: TFE 340 (`tfe0/1/2` @ `0x5c6e000/0x5c75000/0x5c7c000`), CSID 340, CSIPHY v1.2.1 ×3
  (@ `0x5c52000/0x5c54000/0x5c56000`), CCI v1.2 @ `0x5c1b000`, CPAS @ `0x5c11000`.
  SM6225 = QCM2290 + третий CSIPHY/CSID/TFE (адреса/IRQ первых двух совпадают).
- **Что уже сделано (работает на устройстве)**:
  - `camss.c`: добавлены `sm6225_resources` (3× CSIPHY/CSID/TFE), переиспользуется
    обработка `CAMSS_2290` (csiphy_ops_3ph_1_0 / csid_ops_340 / vfe_ops_340);
    compatible `qcom,sm6225-camss` в `camss_dt_match`.
  - `sm6225.dtsi`: узлы `camss@5c11000` (top/csid0-2/csiphy0-2/tpg/vfe0-2, GCC CAMSS-клоки,
    IRQ, ICC, SMMU, `GCC_CAMSS_TOP_GDSC`) и `cci@5c1b000` (`qcom,qcm2290-cci`,
    `qcom,msm8996-cci`); camera-pinctrl (`cci0/1`, `mclk0-3`, `cam_reset0-2`).
  - `fog.dts`: `&camss`/`&cci0` okay; CSI PHY-рельсы `pm6125_l4a` (0.88 V) / `pm6125_l18a` (1.232 V).
  - `pinctrl-khaje.c`: из `khaje_reserved_gpios` убраны пины камеры (18,20-24,27-30,65) —
    без этого `pinctrl` не мог их замуксить (`msm_gpio_init_valid_mask` помечал их невалидными).
  - config: `MEDIA_SUPPORT`, `MEDIA_CAMERA_SUPPORT`, `VIDEO_QCOM_CAMSS`, `I2C_QCOM_CCI`,
    `V4L2_CCI_I2C`, `VIDEO_S5KJN1` (=y).
  - **Проверено**: `camss` probe OK (`/dev/media0`, `vfe0_video0`, `v4l-subdev0..17`),
    `cci0` probe OK и регистрирует 2 i2c-шины (`/sys/bus/i2c/devices/i2c-0`,`i2c-1` →
    `5c1b000.cci`). Ошибок pinctrl/hang нет.
- **Сенсор S5KJN1 — попытка поднять (2026-10-11), пока НЕ работает**:
  - Узел `camera@36` на `&cci0_i2c0` + `&camss port@0` уже в `fog.dts`. Драйвер
    `s5kjn1` **находится** на CCI (`i2c-0`, адрес `0-0036`), т.е. адрес 0x36 правдоподобен.
  - **reset-пин нельзя давать в pinctrl**: `gpiod` (reset-gpios) и `pinctrl` дерутся за пин
    (`cannot get reset GPIO -EINVAL`). В `pinctrl-0` сенсора оставлен только `mclk2_default`.
  - **MCLK-клок не заводится**: `gcc_camss_mclk2_clk` при enable валит
    `WARNING clk-alpha-pll.c:421 wait_for_pll` + `clk.c:1188/1047` (PLL не лочится) — надо
    разобраться с родителем/PLL для CAMSS MCLK (возможно, нужен CAMSS GDSC/CC или другой parent).
  - **PM8008 (камерный PMIC) не отвечает**: узел `pmic@8` (и пробовал `@44`) на `&i2c1`;
    `Failed to set masks in 0x916: -6` (ENXIO) → `failed to add IRQ chip` → MFD не поднимается,
    рельсы `pm8008_l*` не регистрируются. Похоже, PM8008 **не запитан**: его VIN идут с PM6125
    (не заведены) + нужен `chip-en`. В стоке: `qcom,pm8008@8 { reg = <0x88> }`,
    `qcom,pm8008-chip@900`, `pm8008-chip-en`; IRQ = TLMM gpio25 (уже убран из reserved).
    Рекомендация: найти реальные VIN-рельсы PM6125 из стока/схемы, завести `chip-en`,
    и только потом ждать probe. `CONFIG_MFD_QCOM_PM8008`/`REGULATOR_QCOM_PM8008` уже `=y`.
  - Userspace: `v4l-utils`/`libcamera` в rootfs нет — нужен `media-ctl`/`v4l2-ctl`
    для настройки пайплайна и захвата (сейчас можно проверить только наличие `/dev/media0`).
  - Depth (OV02B1B) — драйвера в mainline нет вообще; front (HI-556) — драйвер есть, но ACPI-only
    (нет `of_match_table`), нужна доработка под DT.
  - Сборка `s5kjn1`/`pm8008` как модулей — не делать; они `=y` (иначе не грузятся без sync модулей).
- Полезное: vendor внутри `super` (sda9) монтируется через LP-метаданные:
  geometry @0x1000, header @0x3000 (парсер `/tmp/lpparse.py`); vendor_a extents →
  `mount -o ro,loop,offset=<sectors*512> /dev/sda9 /mnt/v`.
  Стоковый ROM: `/mnt/931/fog_global_images_V14.0.9.0.TGEMIXM_13.0/`.
  Сборка/тест: `REDMI=/mnt/128/Redmi10c bash rootfs/tools/pack-boot-linux.sh` →
  `fastboot boot rootfs/out/boot-linux.img` (неразрушающе).
- **USB на 4/64 (`snps,dis-64bit-dma` — НЕ удалять)**: DWC3 на Khaje декларирует
  `GHWPARAMS0.AWIDTH=64` и `dwc3_probe` ставит 64-битную DMA-маску, но реально к DRAM
  проведены только 32 бита и контроллер НЕ за SMMU (в стоке он за `apps_smmu`
  SID 0x120 с пулом <4 ГБ). На платах с RAM >4 ГБ (rain 4/64) coherent-буферы
  (event/TRB) попадают в ZONE_NORMAL выше 4 ГБ → контроллер пишет «в никуда»:
  `unknown endpoint event 0`, UDC не аттачится, на хосте `-71`/«сбой дескриптора».
  На 3/64 баг замаскирован (вся память <4 ГБ). Свойство `snps,dis-64bit-dma` в
  `usb@4e00000` (dtsi) + клэмп маски в `drivers/usb/dwc3/core.c` после блока
  `AWIDTH==64` — патч обязателен. Проверено: 3/64 работает и после фикса.
- **rootfs: `find -uid $(id -u)` ломает setuid в CI**: в `build-rootfs.sh` sweep
  владельца должен бить ТОЛЬКО по uid владельца оверлея (`stat -c %u`), не по
  `id -u` — под `sudo bash` `id -u`=0 и `chown` всего дерева срезает ВСЕ
  setuid/setgid биты (sudo/su/pkexec/dbus-helper/...). Проверка образа:
  `find / -xdev \( -perm -4000 -o -perm -2000 \) -type f` — должно быть ~23 файла.
- **icc-rpm `usb_axi` keep-alive (2026-10-17): обязателен на ОБОИХ NoC** (snoc+cnoc).
  Бисект на железе без `clk/pd_ignore_unused`: пустые intf-списки или только
  один из двух голосов → hard-hang на USB MMIO/PHY доступе (lockup→panic→ребут).
  `cpu_axi`/`ufs_axi` доказанно не нужны и сняты. ВНИМАНИЕ: тесты голосов
  под `clk_ignore_unused` бессмысленны — флаг физически держит клоки; для
  честной проверки флаги надо снимать из `kernel.config` (`CONFIG_CMDLINE_FORCE`).
- `rebuild-rescue.sh` — `zstd -19` (как build.sh); xz -9e давал заметно более
  медленный бут (kernel-side распаковка initramfs).
- **BT wedge (hci_qca, 2026-10-17):** `Frame reassembly failed (-84)` — безвредный
  boot-spew шум, НЕ признак wedge. Реальный wedge: ~1/10 power-cycle, все 4 ретрая
  с tx timeout → адаптер дерегистрируется. Восстановление БЕЗ ребута: подождать
  ~60с, потом `echo serial0-0 > /sys/bus/serial/drivers/hci_uart_qca/unbind`
  + bind. BT-рельсы общие с Wi-Fi и физически не роняются — пульсы 2400/115200
  единственный реальный power control.
- **Reserved-GPIO свип (2026-10-19):** список сокращён 63→6 пинов. Метод: Android
  sysfs gpio (`gpiochip1167`, база 1167+N, root = `/debug_ramdisk/su`) — export,
  direction/value, `edge=both` с маркерами `try N`; потом `/dev/mem` на Ubuntu
  (IO_STRICT_DEVMEM выкл.) — прямые чтения/записи CTL/IO/INTR_CFG/INTR_STATUS,
  адрес `0x400000 + TILE + 0x1000*N` (WEST 0x100000, EAST 0x900000, SOUTH
  0x500000). Итог: киллеры только **gpio14/15/16/17** (WEST, мгновенный ребут на
  чтении), gpio66/67 припаркованы до CSI-mux. Остальные 52 доказанно живы.
  Таблица состояний — `docs/GPIO-PIN-MAP.md`.
- **ACM-консоль rescue**: требует DTR/RTS для ввода — `serial.Serial`, затем
  `setDTR(True); setRTS(True)`, иначе байты не доходят до shell'а.
- **«reboot» из rescue-initramfs = poweroff**, не перезагрузка (busybox reboot
  без reboot-mode). Для возврата в fastboot из rescue — `reboot -f`, из Ubuntu —
  `reboot bootloader`.
- **gpio14–17 = LPI-пины LPASS-острова — НИКОГДА не разрезервировать** (2026-10-19):
  в стоке это `lpi_i2s3_*`/`qupv3_se5_spi` под `lpi_pinctrl@ac40000` (lpass_tlmm);
  island-owned eGPIO → чтение AP-TLMM регистров = fabric/XPU fault = мгновенный
  ресет. Читаются только со стороны LPASS (gpiochip2). Вендор Qualcomm резервирует
  их сам. Детали: `docs/GPIO-PIN-MAP.md`.
- **НЕ читать MMIO периферийных блоков через `/dev/mem`, когда блок обесточен** (2026-10-19, поймал краш):
  чтение регистров CSIPHY1 (`0x5c54000`) в простое (GDSC/клоки выключены) дало fault на шине и мгновенный ребут SoC.
  Регистры таких блоков (CAMSS/CSIPHY/CSID/VFE, GPU, IPA, UFS PHY) читать только когда блок включён (идёт стрим),
  либо — надёжнее — добавлять принты в сам драйвер. TLMM (`0x400000`) в этом смысле безопасен: он всегда под напряжением.
- **Тайл TLMM нельзя угадывать** (2026-10-20, второй краш по моей вине): адрес пина —
  `0x400000 + TILE + 0x1000*id`, где TILE = WEST `0x100000`, EAST `0x900000`, SOUTH `0x500000`,
  и он берётся из `PINGROUP(id, TILE, ...)` в `pinctrl-khaje.c`. Запись по «чужому» тайлу
  (например, WEST для gpio31/56, которые EAST) попадает в несуществующий регистр и валит SoC.
  Перед любым `/dev/mem` на TLMM — сверить тайл по таблице.
- **ptrace-перехватчик обязан делать `PTRACE_DETACH` при выходе** (2026-10-20, поймал):
  если просто убить процесс-шпион, трассируемые потоки остаются в ptrace-stop, и HAL
  намертво виснет (в нашем случае — камера «фатальная ошибка» до перезагрузки).
  Проверка состояния: `cat /proc/<pid>/task/*/stat | awk '{print $3}'` — не должно быть `T`.
- **`alsaucm -c ... set` в 1.2.15.2 не работает** (2026-12-01): non-interactive
  форма падает `No such file or directory`, хотя UCM-конфиг валиден. Batch
  `alsaucm -b -` и интерактивный `-i` работают. Использовать
  `rain-ucm speaker|earpiece|mic|voicecall on|off` — обёртку над batch-режимом.
- **RTC PM6125 — AP не может писать time-APID** (2026-12-01, уточнено
  2026-12-05): время не пишется не из-за PMIC, а из-за SPMI APID ownership
  (`write_ee != AP`, см. выше). `rtc-clock` сохраняет `(epoch, RTC counter)`
  и восстанавливает системное время при загрузке (+ таймер каждые 5 мин);
  проверка — `journalctl -b -u rtc-clock-restore`, состояние
  `/var/lib/rtc-clock/state`. Android ведёт тот же offset в
  `/data/vendor/time/ats_*`.
- **SIM hot-swap (2026-12-01):** физический вынул/вставил в слоте 1 —
  `uim-hotplug` ловит slot status, `uim-provision` видит
  `Primary GW 'none' / app 'detected' != SIM slot 1`, делает power-off/on +
  UIM reset + `change-provisioning-session`; data возвращается за ~18 с
  (`qmapmux0.0`, ping 0 %). Это проверка исправленного slot-verification пути.
- **Modem auto-enable (2026-12-01):** после `systemctl restart ModemManager` /
  UIM reset модем может остаться в `disabled`/`shutting-down` — `rain-modem-enable.timer`
  каждые 30 с проверяет и делает `mmcli -m <id> --enable`; NetworkManager затем
  поднимает bearer. Проверено: data вернулась за ~32 с, ping 0 %.
- **BT wedge auto-recovery (2026-12-01):** `rain-bt-recover.timer` каждые 45 с
  проверяет наличие `hci0`; если адаптер пропал (симптом wedge), делает
  unbind/bind `serial0-0` + `rfkill unblock bluetooth` + `hciconfig hci0 up`.
  Проверено симуляцией unbind: таймер вернул `hci0 UP RUNNING` за ~36 с.
- **Suspend-тест (2026-12-01):** `rtcwake` писать alarm не может, но
  `/sys/class/rtc/rtc0/wakealarm` пишется — ставить `echo +45 > …wakealarm`
  как безопасный фолбэк. `rtcwake` ещё и обходит `sleep.target`, поэтому
  `rain-bt-suspend` не срабатывает; для теста — `systemctl suspend` (он
  дергает `sleep.target`). После resume BT остаётся rfkill-soft-blocked:
  `rain-bt-suspend.sh rebind` теперь делает `rfkill unblock bluetooth` +
  `hciconfig hci0 up`. Проверено дважды: `suspend_stats success=2 fail=0`,
  ADB/BT/сенсоры возвращаются.
