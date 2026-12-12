# Стабильность mainline-сборки (2026-12-12)

Цель — не новые фичи, а предсказуемость: не падает, не течёт, чисто
восстанавливается, логи без регрессий. Все прогоны — на `fog`/`rain`,
Ubuntu (слот `b`), ядро 7.3.8 + патч, **без SIM**.

## Критерии

- `systemctl is-system-running` = `running`, failed units = **0**.
- `dmesg`: 0 `WARNING`/`BUG:`/`Oops`; нет `EXT4-fs error`/`I/O error`/OOM.
- Периферия после resume/reboot: BT, Wi-Fi, regdom, сенсоры.
- Для soak: нет роста памяти/fd и `journal_err` от точки к точке.

## Результаты

| Тест | Результат |
|---|---|
| Ребут ×5 (`systemctl reboot`) | 5/5 `running`, failed=0, warn=0; hw-matrix 34/0/1 |
| Suspend (до фикса) | 19/21: 2 срыва `qca_suspend -110` |
| Suspend (после фикса) | **20/20**, `fail` не растёт, тот же `boot_id` |
| UFS: 1 ГиБ запись→чтение | md5 совпал после `drop_caches`, 0 ошибок UFS |
| Память: 1.5 ГиБ alloc+touch | без OOM/oops, освободилась |
| Thermal: 8×busy 3 мин | ~37–43 °C, failed=0, без ребута |
| Камеры: 6 прогонов ×20 кадров | все rc=0, 0 warning |
| Wi-Fi / BT reconnect | 3/3 каждый |
| Panic (sysrq `c`) | авто-ребут по `panic=10`, новый `boot_id`, pstore-лог |
| Холодная загрузка | USB/adb поднялись, PA HiFi+sink, journal_err=5, hw-matrix 34/0/1 |
| Soak (5-мин точки, 15 мин) | mem 441→414 MB, fd 1660→1418 — дрейфа нет |

## Найденные и исправленные баги

1. **`hci_qca` unbind → паника** (upstream 7.3.8). `hci_unregister_dev()`
   сносит `hdev->debugfs` раньше, чем `hci_uart_unregister_device()`
   закрывает протокол; `qca_close()` делает `debugfs_remove()` по уже
   отрицательному dentry → NULL `d_inode` в
   `simple_recursive_removal()`. Фикс: каталог `hciN-ibs` под корнем
   debugfs (`drivers/bluetooth/hci_qca.c`).
2. **Гонка suspend ↔ `rain-bt-recover.timer`**: таймер (45 с) видел
   отвязанный `hci0` и привязывал serdev обратно → `qca_suspend -110`.
   Фикс: флаг `/run/rain-bt-suspended` (ставится до unbind, снимается в
   rebind), recovery его уважает.
3. **`panic=10` не применялся**: `CONFIG_CMDLINE_FORCE=y` — cmdline из
   boot-образа игнорируется. Перенесли `panic=10` в `kernel.config`
   (`CONFIG_CMDLINE`), проверено `/sys/module/kernel/parameters/panic`.
4. **Boot-шум `q6asm/q6adm -22`**: PulseAudio пробовал UCM-профиль
   `VoiceCall` (duplex Mic+Earpiece на `hw:0,0`), q6asm отвергал
   `hw_params` (`-ENOMEM`). Профиль убран; `CaptureChannels 1` для моно-
   микрофона; UCM-комментарии — только `#`.

## Репро

```sh
tools/hw-matrix.sh                     # 34 OK / 0 FAIL / 1 skip
tools/stability-soak.sh 24             # часовые снимки в /var/log/rain-soak.log
tools/stability-soak.sh 24 300 /var/log/rain-soak-fast.log   # 5-мин точки
echo +20 > /sys/class/rtc/rtc0/wakealarm && systemctl suspend # resume по RTC
echo c > /proc/sysrq-trigger           # panic=10 → авто-ребут, лог в pstore
```

## Известный безвредный шум

`Bluetooth: hci0: Frame reassembly failed (-84)`, `qcom-q6afe ... Unknown
cmd 0x100f6` (`AFE_CMD_REMOTE_LPASS_CORE_HW_DEVOTE_REQUEST`), `FTS_TS ...
crc abnormal / boot id fail` (панель).

## Что осталось (вне «без SIM»)

- SIM/LTE/SMS/HFP, живой звонок (uplink), палец (fingerprint), камера
  LSC/CCM (нужен свет/калибровка), VCM (замер/донор), GPS (небо).
