#!/bin/bash
# rain-cellular — keep the cellular APN correct for the current operator.
#
# The netplan profile ships with the Tele2 APN as a default.  For any other
# SIM, this helper looks up the MCC/MNC in mobile-broadband-provider-info and
# updates the NetworkManager GSM profile, then makes sure it is connected.
# A 60 s timer re-runs this so SIM hot-swap / operator changes self-heal.
set +e
export PATH=/usr/local/sbin:/usr/local/bin:/usr/sbin:/usr/bin:/sbin:/bin
LOG=/var/log/rain-cellular.log
log() { echo "$(date -Is) $*" >> "$LOG"; }

# Netplan persists NetworkManager profiles as /etc/netplan/90-NM-<uuid>.yaml;
# earlier runs could leave several rain-cellular profiles with different UUIDs.
# Keep one (prefer the active one) so nmcli modify/up are unambiguous.
mapfile -t _rain_profiles < <(timeout 10 nmcli -t -f NAME,UUID,ACTIVE connection show 2>/dev/null \
	| awk -F: '$1=="rain-cellular"{print $3":"$2}')
if [ "${#_rain_profiles[@]}" -gt 1 ]; then
	keep=
	for _e in "${_rain_profiles[@]}"; do
		case "$_e" in yes:*) keep=${_e#*:} ;; esac
	done
	[ -n "$keep" ] || keep=${_rain_profiles[0]#*:}
	for _e in "${_rain_profiles[@]}"; do
		_u=${_e#*:}
		[ "$_u" = "$keep" ] || timeout 10 nmcli connection delete uuid "$_u" >/dev/null 2>&1
	done
	log "removed duplicate rain-cellular profiles (kept $keep)"
fi

# Fast path: no SIM / modem not ready -> exit immediately.  A timer run must
# never block for tens of seconds: systemd keeps the boot transaction open
# until every queued job (including timer-triggered ones) finishes, and a
# 20 s wait here used to stretch "Startup finished" for no reason.
# The timer retries every 20 s, so no waiting loop is needed.
mm=$(timeout 5 mmcli -m 0 2>/dev/null)
echo "$mm" | grep -q 'sim-missing' && exit 0
op=$(echo "$mm" | sed -n 's/.*operator id: *//p' | head -1)
[ -n "$op" ] || exit 0

apn=$(/usr/local/lib/rain-apn.py "$op" 2>/dev/null)
if [ -z "$apn" ]; then
	log "no APN in provider DB for operator $op"
	exit 0
fi

# Own profile (netplan-created profiles are not reliably modifiable).
con=rain-cellular
if ! timeout 10 nmcli -t -f NAME connection show 2>/dev/null | grep -qx "$con"; then
	timeout 10 nmcli connection add type gsm ifname qrtr0 con-name "$con" apn "$apn" \
		ipv4.method auto ipv6.method disabled connection.autoconnect yes \
		gsm.mtu 1496 >/dev/null 2>&1
	log "created profile $con (apn $apn)"
fi
# The old netplan tele2 profile must not race with us.
timeout 10 nmcli connection modify tele2 connection.autoconnect no >/dev/null 2>&1

cur_apn=$(timeout 10 nmcli -t -f gsm.apn connection show "$con" 2>/dev/null | sed 's/^gsm.apn://' | head -1)
changed=0
if [ "$cur_apn" != "$apn" ]; then
	timeout 10 nmcli connection modify "$con" gsm.apn "$apn" connection.autoconnect yes \
		ipv4.method auto ipv6.method disabled gsm.mtu 1496 >/dev/null 2>&1
	changed=1
	log "operator $op: APN '$cur_apn' -> '$apn' on $con"
fi

have_ip() {
	ip -4 -br addr show 2>/dev/null | awk '$1 ~ /^qmap/ && $3 ~ /\// {found=1} END{exit !found}'
}

state=$(timeout 10 nmcli -t -f NAME,STATE connection show 2>/dev/null | awk -F: -v c="$con" '$1==c{print $2}')
if [ "$changed" = "1" ] || [ "$state" != "activated" ] || ! have_ip; then
	for attempt in 1 2; do
		timeout 30 nmcli connection up "$con" >/dev/null 2>&1
		sleep 5
		if have_ip; then
			log "connected $con (apn $apn)"
			exit 0
		fi
	done
	# NM can report "connected" while the bearer has no IP after a modem
	# restart; a NetworkManager restart re-probes and re-applies it.
	log "no cellular IPv4 on $con; restarting NetworkManager"
	systemctl restart NetworkManager >/dev/null 2>&1
fi
