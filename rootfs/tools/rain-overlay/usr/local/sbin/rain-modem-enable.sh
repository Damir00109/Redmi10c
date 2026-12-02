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

# Without a card the modem legitimately stays failed and ModemManager may not
# export a modem object at all; restarting it every 30 s would just loop.
if ! timeout 5 qmicli -d qrtr://0 --uim-get-slot-status 2>/dev/null \
	| grep -q "Card status: present"; then
	exit 0
fi

# Never block the timer job for long: systemd keeps the boot transaction open
# until timer-triggered jobs finish, and a 60 s wait here used to stretch
# "Startup finished" even with no SIM.  The timer retries every 30 s anyway.
path=$(timeout 5 mmcli -L 2>/dev/null | grep -o '/org/freedesktop/ModemManager1/Modem/[0-9]*' | head -1)
if [ -z "$path" ]; then
	# After resume ModemManager sometimes loses the qcom-soc modem object even
	# though QMI over qrtr still works.  A scan alone may not re-create it,
	# because the qcom-soc physdev lost its ports during the power transition;
	# restarting MM re-reads the tagged ports (verified with a real SIM).
	timeout 5 mmcli --scan-modems >/dev/null 2>&1
	sleep 5
	path=$(timeout 5 mmcli -L 2>/dev/null | grep -o '/org/freedesktop/ModemManager1/Modem/[0-9]*' | head -1)
	if [ -z "$path" ]; then
		log "no modem object; restarting ModemManager"
		systemctl restart ModemManager >/dev/null 2>&1
		for _ in 1 2 3 4 5 6 7 8 9 10; do
			sleep 2
			path=$(timeout 5 mmcli -L 2>/dev/null | grep -o '/org/freedesktop/ModemManager1/Modem/[0-9]*' | head -1)
			[ -n "$path" ] && break
		done
	fi
fi
[ -n "$path" ] || exit 0

id=${path##*/}
out=$(timeout 5 mmcli -m "$id" 2>/dev/null)
state=$(echo "$out" | sed -n 's/.*state: *//p' | head -1)
# SIM absent -> enabling cannot succeed; stay quiet until a card is inserted.
if echo "$out" | grep -q 'sim-missing'; then
	exit 0
fi
case "$state" in
	*disabled*|*shutting-down*|*failed*)
		if timeout 10 mmcli -m "$id" --enable >/dev/null 2>&1; then
			log "enabled modem $id (was ${state:-unknown})"
		else
			log "failed to enable modem $id (state ${state:-unknown})"
		fi
		;;
	*)
		log "modem $id state ${state:-unknown}; no action"
		;;
esac
