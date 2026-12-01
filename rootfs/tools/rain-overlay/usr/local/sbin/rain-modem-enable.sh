#!/bin/bash
# rain-modem-enable — take the Qualcomm modem out of disabled/shutting-down.
#
# ModemManager can leave the modem disabled after a restart or UIM reset
# (observed 2026-12-01: state: disabled, no qmapmux).  This helper enables it
# and lets NetworkManager reconnect the bearer.
set +e
export PATH=/usr/local/sbin:/usr/local/bin:/usr/sbin:/usr/bin:/sbin:/bin
LOG=/var/log/rain-modem-enable.log
log() { echo "$(date -Is) $*" >> "$LOG"; }

[ "$(systemctl is-active ModemManager)" = "active" ] || { log "ModemManager inactive; skip"; exit 0; }

path=
for _ in $(seq 1 30); do
	path=$(mmcli -L 2>/dev/null | grep -o '/org/freedesktop/ModemManager1/Modem/[0-9]*' | head -1)
	[ -n "$path" ] && break
	sleep 2
done
[ -n "$path" ] || { log "no modem in ModemManager"; exit 0; }

id=${path##*/}
out=$(mmcli -m "$id" 2>/dev/null)
state=$(echo "$out" | sed -n 's/.*state: *//p' | head -1)
# SIM absent -> enabling cannot succeed; stay quiet until a card is inserted.
if echo "$out" | grep -q 'sim-missing'; then
	exit 0
fi
case "$state" in
	*disabled*|*shutting-down*|*failed*)
		if mmcli -m "$id" --enable >/dev/null 2>&1; then
			log "enabled modem $id (was ${state:-unknown})"
		else
			log "failed to enable modem $id (state ${state:-unknown})"
		fi
		;;
	*)
		log "modem $id state ${state:-unknown}; no action"
		;;
esac
