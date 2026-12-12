#!/bin/bash
# rain-bt-recover — self-heal the QCA Bluetooth controller after a wedge.
#
# hci_qca can wedge on ~1/10 power-cycles: all init retries time out and
# the adapter deregisters (hci0 disappears).  The documented recovery is
# unbind/bind of the serdev, which power-cycles the controller.  A timer
# runs this check; if hci0 is present we do nothing.
set +e
export PATH=/usr/local/sbin:/usr/local/bin:/usr/sbin:/usr/bin:/sbin:/bin

DRV=/sys/bus/serial/drivers/hci_uart_qca
DEV=serial0-0
LOG=/var/log/rain-bt-recover.log
log() { echo "$(date -Is) $*" >> "$LOG"; }

# Adapter is present: nothing to do (also covers a user-powered-off radio).
[ -e /sys/class/bluetooth/hci0 ] && exit 0

# A sleep transition detached the serdev on purpose; do not bind it back
# (that races with the freeze and makes qca_suspend abort the whole sleep).
[ -e /run/rain-bt-suspended ] && exit 0

# Do not fight a deliberately rfkill-blocked radio.
if rfkill list bluetooth 2>/dev/null | grep -q "Soft blocked: yes"; then
	log "hci0 missing but bluetooth is soft-blocked; skip"
	exit 0
fi

# Only recover while bluetoothd is supposed to be running.
systemctl is-active --quiet bluetooth || {
	log "hci0 missing but bluetooth.service is inactive; skip"
	exit 0
}

log "hci0 missing; recovering $DEV"
if [ -e "$DRV/$DEV" ]; then
	echo "$DEV" > "$DRV/unbind"
	sleep 1
fi
if ! echo "$DEV" > "$DRV/bind"; then
	log "rebind FAILED"
	exit 1
fi

for _ in $(seq 1 20); do
	[ -e /sys/class/bluetooth/hci0 ] && break
	sleep 0.5
done
rfkill unblock bluetooth 2>/dev/null || true
hciconfig hci0 up 2>/dev/null || true
log "recovered: $(hciconfig hci0 2>/dev/null | sed -n '3p')"
