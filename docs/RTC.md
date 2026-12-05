# RTC PM6125 — почему «read-only» и как живёт время

Обновлено: 2026-12-05. Разобрано по исходникам стока
`/mnt/931/LIneageOS/kernel_sm6225` и `/mnt/931/LIneageOS/los24`
(device/xiaomi/fog, vendor/xiaomi/fog) + проверено на живом Android.

## Коротко

RTC **не сломан и не «hardware write-protect»**. Счётчик RTC идёт,
alarm-регистры пишутся. AP не может писать только **time-регистры**:
SPMI PMIC arbiter не даёт AP (EE0) доступ к RTC time-APID
(`write_ee != AP`). Поэтому и Android, и Ubuntu держат **offset** от
общего raw-счётчика. Менять сам RTC нельзя — это рассинхронизирует
Android.

## 1. Vendor-ядро

`arch/arm64/boot/dts/vendor/qcom/pm6125.dtsi`:

```dts
pm6125_rtc: qcom,pm6125_rtc {
    compatible = "qcom,pm8941-rtc";
    interrupts = <0x0 0x61 0x1 IRQ_TYPE_NONE>;
};
```

Свойства `allow-set-time` нет. Vendor `drivers/rtc/rtc-pm8xxx.c`:

```c
if (!rtc_dd->allow_set_time)
    return -EACCES;
```

Но даже с `allow-set-time` запись не пройдёт: `drivers/spmi/spmi-pmic-arb.c`
в `pmic_arb_offset_v*()` проверяет

```c
if (pmic_arb->apid_data[apid].write_ee != pmic_arb->ee) {
    dev_err(..., "disallowed SPMI write to sid=%u, addr=0x%04X\n", ...);
    return -EPERM;
}
```

AP — это EE0 (`qcom,ee = <0>` в `bengal.dtsi`/`khaje.dtsi`). RTC
time-APID принадлежит другому EE, поэтому запись time-регистров
отклоняется на уровне SPMI-драйвера, ещё до PMIC. Alarm-APID — AP,
поэтому `/sys/class/rtc/rtc0/wakealarm` пишется и работает.

Матрица mainline (`sm6225.dtsi`) устроена так же: `qcom,ee = <0>`,
`pm6125_rtc` без `allow-set-time`.

## 2. Android: time_daemon + ats_*

`device/xiaomi/fog/init/init.qcom.rc`:

```
service time_daemon /vendor/bin/time_daemon
    class main
    user system
    group system
    capabilities SYS_TIME
```

`init.time_daemon.rc` стартует его на `post-fs-data` при encrypted data.
В бинаре есть строки `/dev/rtc0`, `/data/vendor/time`, `ats_%d`,
`time_genoff`, `RTC transaction failed/successful`. То есть time_daemon
читает RTC, пробует транзакцию, а при отказе хранит **offset** в
`/data/vendor/time/ats_*` (8 байт, little-endian, миллисекунды).

Проверено на устройстве (Android, root):

```
rtc  = 24 382 732        # /sys/class/rtc/rtc0/since_epoch
now  = 1 796 478 819     # date +%s
ats  = 1 772 096 089 297 # od -tu8 /data/vendor/time/ats_1
rtc + ats/1000 = 1 796 478 821 ≈ now  (±2 с)
```

`ats_1`, `ats_2`, `ats_16` содержат один и тот же offset — разные
time-base, одна шкала.

## 3. Ubuntu: rtc-clock

`/usr/local/sbin/rtc-clock` (rootfs-overlay) хранит
`/var/lib/rtc-clock/state`:

```
1796415083 24318994
```

Это `(epoch, RTC counter)`. Offset:

```
1 796 415 083 − 24 318 994 = 1 772 096 089 с
```

— **тот же самый offset**, что у Android (`ats/1000`). Raw-счётчик
общий: обе ОС читают один и тот же PMIC RTC и добавляют каждый свой
offset. При загрузке:

```
new_epoch = saved_epoch + (rtc_now - rtc_saved)
```

Плюс `fake-hwclock` для первых секунд, пока `rtc-clock-restore` не
отработал. Таймер `rtc-clock-save.timer` сохраняет state каждые 5 мин.

## 4. Что можно и нельзя

- **Не добавлять `allow-set-time`**: SPMI всё равно вернёт `-EPERM`
  (`disallowed SPMI write`), а если бы и прошло — сломало бы offset
  Android.
- **Не менять RTC counter** из mainline: Android вычисляет время как
  `rtc + ats`, старый `ats` после смены RTC даст ~2083 год до NTP.
- **Правильное решение** — текущее: raw RTC не трогать, offset вести
  в каждой ОС (Android `ats_*`, Ubuntu `rtc-clock`). Это ровно то, что
  делает сток.
- **Alarm** можно использовать (`wakealarm`), он не зависит от
  time-APID.

## 5. Проверка

В Linux:

```sh
cat /sys/class/rtc/rtc0/since_epoch
cat /var/lib/rtc-clock/state      # epoch rtc_counter
journalctl -b -u rtc-clock-restore
hwclock -w                        # ожидаемо -EPERM/-ENODEV, не лечится
```

В Android:

```sh
su -c 'cat /sys/class/rtc/rtc0/since_epoch; date +%s; od -An -tu8 /data/vendor/time/ats_1'
```

## Файлы

- `rootfs/tools/rain-overlay/usr/local/sbin/rtc-clock`
- `rootfs/tools/rain-overlay/etc/systemd/system/rtc-clock-restore.service`
- `rootfs/tools/rain-overlay/etc/systemd/system/rtc-clock-save.service`
- `rootfs/tools/rain-overlay/etc/systemd/system/rtc-clock-save.timer`
