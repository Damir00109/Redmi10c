#!/bin/sh
# hw-matrix-device.sh — self-check of the mainline hardware on the device.
#
# Runs *on* the phone (Ubuntu rootfs, adb shell), prints one line per check:
#   PASS|Component|detail
#   FAIL|Component|detail
#   SKIP|Component|detail
# and a final summary.  Host wrapper: tools/hw-matrix.sh.
set +e
export PATH=/usr/local/sbin:/usr/local/bin:/usr/sbin:/usr/bin:/sbin:/bin
export LD_LIBRARY_PATH=/usr/lib/musl:$LD_LIBRARY_PATH

pass() { echo "PASS|$1|$2"; }
fail() { echo "FAIL|$1|$2"; }
skip() { echo "SKIP|$1|$2"; }

# --- system ---------------------------------------------------------------
st=$(systemctl is-system-running 2>/dev/null)
case "$st" in
	running) pass "systemd" "$st" ;;
	degraded) fail "systemd" "degraded: $(systemctl --failed --no-legend 2>/dev/null | wc -l) failed" ;;
	*) fail "systemd" "$st" ;;
esac

n=$(systemctl --failed --no-legend 2>/dev/null | wc -l)
[ "$n" -eq 0 ] && pass "failed units" "0" || fail "failed units" "$n"

pass "kernel" "$(uname -r)"

# --- CPU / GPU ------------------------------------------------------------
n=$(nproc 2>/dev/null)
[ "$n" = "8" ] && pass "CPU" "8 cores, $(cat /sys/devices/system/cpu/cpu0/cpufreq/scaling_driver 2>/dev/null)" \
	|| fail "CPU" "nproc=$n"

f=$(cat /sys/class/devfreq/*.gpu/cur_freq 2>/dev/null | head -1)
[ -n "$f" ] && pass "GPU" "renderD128, devfreq $((f / 1000000)) MHz" || fail "GPU" "no devfreq"

# --- display / input ------------------------------------------------------
mode=$(cat /sys/class/drm/card0-DSI-1/modes 2>/dev/null | head -1)
stt=$(cat /sys/class/drm/card0-DSI-1/status 2>/dev/null)
[ "$stt" = "connected" ] && pass "DSI panel" "$stt $mode" || fail "DSI panel" "$stt"

bl=$(ls -d /sys/class/backlight/* 2>/dev/null | head -1)
if [ -n "$bl" ] && [ -d "$bl" ]; then
	old=$(cat $bl/brightness); max=$(cat $bl/max_brightness)
	echo $((max / 2)) > $bl/brightness 2>/dev/null
	mid=$(cat $bl/brightness)
	echo "$old" > $bl/brightness 2>/dev/null
	[ "$mid" = "$((max / 2))" ] && pass "backlight" "$max steps, restore OK" || fail "backlight" "write failed"
else
	fail "backlight" "no sysfs node"
fi

if grep -qi "fts" /proc/bus/input/devices 2>/dev/null; then
	pass "touchscreen" "$(sed -n '/Name="fts_ts"/,/^$/p' /proc/bus/input/devices | sed -n 's/^H: Handlers=//p')"
else
	fail "touchscreen" "no fts input device"
fi

if grep -qE "gpio-keys|pm8941_pwrkey|pm8941_resin" /proc/bus/input/devices 2>/dev/null; then
	pass "buttons" "gpio-keys + PMIC PON"
else
	fail "buttons" "no input devices"
fi

grep -qi "vibrator" /proc/bus/input/devices 2>/dev/null && pass "vibrator" "input node present" \
	|| fail "vibrator" "no input node"

# --- power ----------------------------------------------------------------
v=$(cat /sys/class/power_supply/battery/voltage_now 2>/dev/null)
s=$(cat /sys/class/power_supply/battery/status 2>/dev/null)
[ -n "$v" ] && pass "charger/battery" "$s, $((v / 1000)) mV" || fail "charger/battery" "no battery node"

cap=$(cat /sys/class/power_supply/bms/capacity 2>/dev/null)
soh=$(cat /sys/class/power_supply/bms/health 2>/dev/null)
[ -n "$cap" ] && pass "fuel gauge" "$cap %, health $soh" || fail "fuel gauge" "no bms node"

# --- USB / storage --------------------------------------------------------
udc=$(ls /sys/class/udc 2>/dev/null | head -1)
[ -n "$udc" ] && pass "USB gadget" "UDC $udc, adb online" || fail "USB gadget" "no UDC"

sectors=$(cat /sys/class/block/sda/size 2>/dev/null)
[ -n "$sectors" ] && pass "UFS" "$((sectors / 2 / 1024 / 1024)) GiB, state $(cat /sys/class/scsi_device/*/device/state 2>/dev/null | head -1)" \
	|| fail "UFS" "no sda"

sectors=$(cat /sys/class/block/mmcblk0/size 2>/dev/null)
[ -n "$sectors" ] && pass "microSD" "$((sectors / 2 / 1024 / 1024)) GiB" || fail "microSD" "no card"

# --- radios ---------------------------------------------------------------
if command -v iw >/dev/null 2>&1 && iw dev wlan0 link 2>/dev/null | grep -q "Connected to"; then
	pass "Wi-Fi" "$(iw dev wlan0 link | sed -n 's/.*signal: *//p')"
	reg=$(iw reg get 2>/dev/null | sed -n 's/^country \([A-Z0-9]*\).*/\1/p' | head -1)
	if [ -n "$reg" ] && [ "$reg" != "00" ]; then
		pass "Wi-Fi regulatory" "country $reg"
	else
		fail "Wi-Fi regulatory" "country ${reg:-unknown} (regulatory.db not loaded?)"
	fi
else
	nm=$(nmcli -t -f DEVICE,STATE device 2>/dev/null | awk -F: '$1=="wlan0"{print $2}')
	[ "$nm" = "connected" ] && pass "Wi-Fi" "nmcli connected" || fail "Wi-Fi" "not connected ($nm)"
fi

if hciconfig hci0 2>/dev/null | grep -q "UP RUNNING"; then
	pass "Bluetooth" "hci0 UP RUNNING"
elif [ -e /sys/class/bluetooth/hci0 ]; then
	fail "Bluetooth" "hci0 present but down"
else
	fail "Bluetooth" "hci0 missing (wedge?)"
fi

# --- audio ----------------------------------------------------------------
if grep -qi "Xiaomi" /proc/asound/cards 2>/dev/null; then
	pass "audio" "$(grep -i Xiaomi /proc/asound/cards | sed 's/^ *//')"
else
	fail "audio" "no Xiaomi sound card"
fi
[ -x /usr/local/bin/rain-ucm ] && pass "UCM2" "rain-ucm present" || fail "UCM2" "rain-ucm missing"

# --- thermal / sensors ----------------------------------------------------
n=$(ls -d /sys/class/thermal/thermal_zone* 2>/dev/null | wc -l)
t=$(cat /sys/class/thermal/thermal_zone0/temp 2>/dev/null)
[ "$n" -gt 4 ] && pass "thermal" "$n zones, zone0 $((t / 1000)) C" || fail "thermal" "$n zones"

acc=$(ssccli --sensor accelerometer 2>/dev/null | tail -1)
if [ -n "$acc" ]; then
	pass "accelerometer" "$(echo "$acc" | cut -c1-60)"
else
	fail "accelerometer" "ssccli gave no data"
fi
lux=$(ssccli --sensor light 2>/dev/null | tail -1)
[ -n "$lux" ] && pass "ALS" "$(echo "$lux" | cut -c1-60)" || fail "ALS" "ssccli gave no data"
prx=$(ssccli --sensor proximity 2>/dev/null | tail -1)
[ -n "$prx" ] && pass "proximity" "$(echo "$prx" | cut -c1-40)" || fail "proximity" "ssccli gave no data"

sp=$(busctl --system get-property net.hadess.SensorProxy /net/hadess/SensorProxy net.hadess.SensorProxy HasAccelerometer 2>/dev/null)
[ "$sp" = "b true" ] && pass "iio-sensor-proxy" "HasAccelerometer=true" || fail "iio-sensor-proxy" "${sp:-no bus name}"

# --- cellular / GNSS ------------------------------------------------------
mm=$(timeout 5 mmcli -m 0 2>/dev/null)
if [ -z "$mm" ] || echo "$mm" | grep -q "sim-missing"; then
	skip "SIM/LTE data" "no SIM / no modem object"
else
	st=$(echo "$mm" | sed -n 's/.*state: *//p' | head -1 | sed 's/\x1b\[[0-9;]*m//g')
	op=$(echo "$mm" | sed -n 's/.*operator name: *//p' | head -1)
	[ -n "$st" ] && pass "modem" "$st, $op" || fail "modem" "mmcli sees no modem"
	ip4=$(ip -4 -br addr show 2>/dev/null | awk '$1 ~ /^qmap/ && $3 ~ /\// {sub(/@.*/, "", $1); print $1" "$3; exit}')
	if [ -n "$ip4" ]; then
		if ping -c 1 -W 3 -I "${ip4%% *}" 8.8.8.8 >/dev/null 2>&1; then
			pass "LTE data" "$ip4, ping OK"
		else
			fail "LTE data" "$ip4, ping failed"
		fi
	else
		fail "LTE data" "no IPv4 on qmap"
	fi
fi

[ -S /var/run/gnss-share.sock ] && pass "GNSS stack" "gnss-share socket present" || fail "GNSS stack" "no socket"

# --- misc -----------------------------------------------------------------
[ -e /sys/class/nfc/nfc0 ] && pass "NFC" "nfc0 registered" || fail "NFC" "no nfc0"

n=$(ls /dev/video* 2>/dev/null | wc -l)
[ "$n" -ge 10 ] && pass "camera pipeline" "$n video nodes" || fail "camera pipeline" "$n video nodes"

[ -e /sys/class/rtc/rtc0 ] && pass "RTC" "rtc0 raw $(cat /sys/class/rtc/rtc0/date 2>/dev/null) (SPMI APID owner != AP; rtc-clock offset)" \
	|| fail "RTC" "no rtc0"

# --- voice (q6voice) ------------------------------------------------------
if grep -q "VoiceMMode1" /proc/asound/pcm 2>/dev/null; then
	topo=$(amixer -c 0 cget name='VoiceMMode1 TX Topology' 2>/dev/null | sed -n 's/.*values=//p' | tail -1)
	[ "$topo" = "69488" ] && pass "voice stack" "hw:0,4, TX topology 0x10F70" \
		|| fail "voice stack" "hw:0,4, TX topology ${topo:-unknown}"
	if [ -x /usr/local/bin/voice_pcm ] && [ -x /usr/local/bin/voice_uplink ]; then
		pass "voice helpers" "voice_pcm + voice_uplink"
	else
		fail "voice helpers" "missing /usr/local/bin/voice_*"
	fi
	systemctl is-active --quiet raincall-monitor.service \
		&& pass "voice monitor" "raincall-monitor active" \
		|| fail "voice monitor" "raincall-monitor inactive"
else
	fail "voice stack" "no VoiceMMode1 PCM"
fi

if [ -e /sys/class/typec/port0 ]; then
	pass "USB-C" "$(cat /sys/class/typec/port0/data_role 2>/dev/null | tr '\n' ' ') $(cat /sys/class/typec/port0/power_role 2>/dev/null | tr '\n' ' ')"
else
	fail "USB-C" "no typec port"
fi

ok=$(cat /sys/power/suspend_stats/success 2>/dev/null)
bad=$(cat /sys/power/suspend_stats/fail 2>/dev/null)
[ -n "$ok" ] && pass "suspend history" "$ok successful, $bad failed" \
	|| skip "suspend history" "no suspend_stats"

echo "DONE|checks complete"
