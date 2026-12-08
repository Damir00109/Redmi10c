#!/bin/sh
# Power on the QCA Bluetooth adapter once per boot.
#
# A cold boot leaves hci0 rfkill-soft-blocked: Ubuntu's BlueZ ships
# AutoEnable=false and systemd-rfkill restores the saved "blocked" flag
# (/var/lib/systemd/rfkill/platform-4a8c000.serial:bluetooth).  Without
# this the adapter stays DOWN and A2DP/HFP never come up.
set -u

for _ in $(seq 1 40); do
	[ -e /sys/class/bluetooth/hci0 ] && break
	sleep 0.5
done
[ -e /sys/class/bluetooth/hci0 ] || exit 0

rfkill unblock bluetooth 2>/dev/null || true
hciconfig hci0 up 2>/dev/null || true

# BlueZ keeps its own Powered state; sync it while bluetoothd finishes
# D-Bus registration.
for _ in $(seq 1 10); do
	bluetoothctl power on >/dev/null 2>&1 && break
	sleep 1
done

hciconfig hci0 2>/dev/null | grep -q "UP RUNNING"
