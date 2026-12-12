#!/bin/sh
# Hourly stability snapshot for the Redmi 10C mainline bring-up.
#
#   stability-soak.sh [hours] [interval_seconds] [logfile]
#
# Appends one block per interval (default 1 h) to /var/log/rain-soak.log so
# the run survives adb/host disconnects.  For a quick in-session drift check
# use e.g. `stability-soak.sh 24 300 /var/log/rain-soak-fast.log`.
H=${1:-24}
IV=${2:-3600}
L=${3:-/var/log/rain-soak.log}
i=0

[ -w /var/log ] || exit 1
while [ "$i" -lt "$H" ]; do
	i=$((i + 1))
	{
		echo "=== $(date -u +%FT%TZ) up=$(cut -d' ' -f1 /proc/uptime) boot=$(cut -c1-8 /proc/sys/kernel/random/boot_id)"
		echo "state=$(systemctl is-system-running 2>/dev/null) failed=$(systemctl --failed --no-legend | wc -l)"
		echo "kmsg_warn=$(dmesg | grep -cE 'WARNING|BUG:|Oops') journal_err=$(journalctl -b -p err --no-pager 2>/dev/null | wc -l)"
		echo "mem=$(free -m | awk '/Mem:/{print $3"/"$2"MB"}') fd=$(cut -d' ' -f1-2 /proc/sys/fs/file-nr | tr '\t' '/')"
		echo "load=$(cut -d' ' -f1-3 /proc/loadavg) temp=$(cat /sys/class/thermal/thermal_zone0/temp 2>/dev/null)"
		echo "suspend=$(cat /sys/power/suspend_stats/success 2>/dev/null)/$(cat /sys/power/suspend_stats/fail 2>/dev/null)"
		echo "ufs=$(df -h / | awk 'NR==2{print $3"/"$2}') wlan=$(iw dev wlan0 link 2>/dev/null | awk '/SSID/{print $2}') bt=$(hciconfig hci0 2>/dev/null | awk '/RUNNING/{print "up"}')"
	} >>"$L" 2>&1
	[ "$i" -lt "$H" ] && sleep "$IV"
done
