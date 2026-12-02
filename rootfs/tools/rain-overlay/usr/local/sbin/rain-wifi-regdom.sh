#!/bin/sh
# rain-wifi-regdom — remember/restore the wireless regulatory domain.
#
# cfg80211 learns the country from the AP's 802.11d IE, but after s2idle
# resume ath10k reconnects without re-applying it and `iw reg get` falls back
# to world domain (00).  Save the learned country when wlan comes up and
# restore it from a resume hook.
set +e
export PATH=/usr/local/sbin:/usr/local/bin:/usr/sbin:/usr/bin:/sbin:/bin
STATE=/var/lib/rain-wifi-regdom
FALLBACK=CN

country() {
	iw reg get 2>/dev/null | sed -n 's/^country \([A-Z0-9]*\).*/\1/p' | head -1
}

case "${1:-}" in
save)
	cur=$(country)
	if [ -n "$cur" ] && [ "$cur" != "00" ]; then
		mkdir -p "$(dirname "$STATE")"
		echo "$cur" > "$STATE"
	fi
	;;
restore|"")
	cur=$(country)
	[ -n "$cur" ] && [ "$cur" != "00" ] && exit 0
	reg=$(cat "$STATE" 2>/dev/null)
	[ -n "$reg" ] || reg=$FALLBACK
	if iw reg set "$reg" 2>/dev/null; then
		logger -t rain-wifi "regulatory domain restored to $reg"
	fi
	;;
esac
exit 0
