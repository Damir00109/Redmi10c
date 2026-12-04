#!/bin/sh
# camshot.sh — capture one frame from a Redmi 10C camera over ADB and turn it
# into a preview PNG on the host.
#
#   tools/camera/camshot.sh rear  [out.png] [frames]
#   tools/camera/camshot.sh front [out.png] [frames]
#   tools/camera/camshot.sh depth [out.png] [frames]
#
# The device must be running mainline Linux with ADB up.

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
	# The sensor streams as SGRBG10/pgAA on the V4L2 side, but the raw
	# pixel order is BGGR (SBGGR10); using SGRBG10 here gives a green cast.
	W=4080; H=3072; PAT=SBGGR10; STRIDE=5104 ;;
front)
	W=2592; H=1944; PAT=SGRBG10; STRIDE=0 ;;
depth)
	W=1600; H=1200; PAT=Y10; STRIDE=0 ;;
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
adb shell "chmod 755 /tmp/raincam; /tmp/raincam $CAM $FRAMES /tmp/raincam-$CAM.raw"
adb pull "/tmp/raincam-$CAM.raw" "$RAW" >/dev/null

python3 "$ROOT/tools/camera/raw2png.py" "$RAW" "$OUT" \
	--width "$W" --height "$H" --pattern "$PAT" --stride "$STRIDE" --frame 0

echo "raw: $RAW"
