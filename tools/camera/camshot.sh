#!/bin/sh
# camshot.sh — capture one frame from a Redmi 10C camera over ADB, run a
# simple auto-exposure pass and turn it into a preview PNG on the host.
#
#   tools/camera/camshot.sh rear  [out.png] [frames]
#   tools/camera/camshot.sh front [out.png] [frames]
#   tools/camera/camshot.sh depth [out.png] [frames]
#
# Set AUTO=0 to skip the probe pass, or EXPOSURE/GAIN/DGAIN to force
# controls.  The device must be running mainline Linux with ADB up.

set -eu

ROOT=$(cd "$(dirname "$0")/../.." && pwd)
CAM=${1:-}
OUT=${2:-}
FRAMES=${3:-1}

usage() {
	echo "usage: $0 {rear|front|depth} [out.png] [frames]" >&2
	exit 2
}
[ -n "$CAM" ] || usage

case "$CAM" in
rear)
	W=4080; H=3072; PAT=SGRBG10; STRIDE=5104
	SENSOR="s5kjn1 0-0010"
	EXP=4000; GAIN=32; DGAIN=; GAIN_MAX=64; EXP_MIN=8; EXP_MAX=4266
	;;
front)
	W=2592; H=1944; PAT=SGRBG10; STRIDE=0
	SENSOR="hi556 1-0028"
	EXP=2066; GAIN=64; DGAIN=256; GAIN_MAX=240; EXP_MIN=6; EXP_MAX=2066
	;;
depth)
	W=1600; H=1200; PAT=Y10; STRIDE=0
	SENSOR="ov02b1b 1-003c"
	EXP=768; GAIN=124; DGAIN=; GAIN_MAX=248; EXP_MIN=4; EXP_MAX=1231
	;;
*)
	usage ;;
esac

[ "$(adb get-state 2>/dev/null || true)" = "device" ] || {
	echo "ADB device not found" >&2
	exit 1
}

TMP=${TMPDIR:-/tmp}
RAW="$TMP/raincam-$CAM.raw"
[ -n "$OUT" ] || OUT="./${CAM}-$(date +%Y%m%d-%H%M%S).png"

adb push "$ROOT/rootfs/tools/rain-overlay/usr/local/sbin/raincam" /tmp/raincam >/dev/null
NODE=$(adb shell "media-ctl -d /dev/media0 -e \"$SENSOR\"" 2>/dev/null | tr -d '\r')

setctrl() {
	# $1 exposure, $2 analogue gain, $3 optional digital gain
	if [ -n "${3:-}" ]; then
		adb shell "v4l2-ctl -d \"$NODE\" --set-ctrl=exposure=$1,analogue_gain=$2,digital_gain=$3" >/dev/null 2>&1 || true
	else
		adb shell "v4l2-ctl -d \"$NODE\" --set-ctrl=exposure=$1,analogue_gain=$2" >/dev/null 2>&1 || true
	fi
}

capture() {
	adb shell "raincam $CAM $FRAMES /tmp/raincam-$CAM.raw" >/dev/null
	adb pull "/tmp/raincam-$CAM.raw" "$RAW" >/dev/null
}

AUTO=${AUTO:-1}
if [ "$AUTO" = "1" ]; then
	i=0
	while [ "$i" -lt 4 ]; do
		i=$((i + 1))
		setctrl "$EXP" "$GAIN" "$DGAIN"
		capture
		STATS=$(python3 "$ROOT/tools/camera/rawstat.py" "$RAW" \
			--width "$W" --height "$H" --stride "$STRIDE" 2>/dev/null || true)
		MEAN=$(echo "$STATS" | sed -n 's/.*mean=\([0-9.]*\).*/\1/p')
		[ -n "$MEAN" ] || break
		M=${MEAN%%.*}
		echo "auto-exposure[$i]: mean=$M exposure=$EXP gain=$GAIN"
		if [ "$M" -ge 350 ] && [ "$M" -le 600 ] 2>/dev/null; then
			break
		fi
		if [ "$M" -lt 350 ] 2>/dev/null; then
			# Too dark: open the shutter first, then raise analogue gain.
			if [ "$EXP" -lt "$EXP_MAX" ]; then
				EXP=$((EXP * 3 / 2))
				[ "$EXP" -gt "$EXP_MAX" ] && EXP=$EXP_MAX
			else
				GAIN=$((GAIN * 3 / 2))
				[ "$GAIN" -gt "$GAIN_MAX" ] && GAIN=$GAIN_MAX
			fi
		else
			# Too bright: drop gain first to keep the image clean.
			if [ "$GAIN" -gt 4 ]; then
				GAIN=$((GAIN * 2 / 3))
			else
				EXP=$((EXP * 2 / 3))
				[ "$EXP" -lt "$EXP_MIN" ] && EXP=$EXP_MIN
			fi
		fi
	done
fi

capture
python3 "$ROOT/tools/camera/raw2png.py" "$RAW" "$OUT" \
	--width "$W" --height "$H" --pattern "$PAT" --stride "$STRIDE" --frame 0

echo "raw: $RAW"
