#!/bin/bash
# hw-matrix.sh — run the mainline hardware self-check on the phone.
#
#   tools/hw-matrix.sh            # table on stdout
#   tools/hw-matrix.sh --markdown # markdown table (for docs/)
#
# Requires the device booted into the Ubuntu rootfs with adb online.
set +e
cd "$(dirname "$0")/.." || exit 1
ADB=${ADB:-adb}

if ! $ADB devices | grep -q 'device$'; then
	echo "no adb device" >&2
	exit 1
fi

$ADB push tools/hw-matrix-device.sh /tmp/hw-matrix-device.sh >/dev/null 2>&1 || {
	echo "failed to push the device script" >&2
	exit 1
}
$ADB shell 'chmod 755 /tmp/hw-matrix-device.sh; sh /tmp/hw-matrix-device.sh' 2>/dev/null | tr -d '\r' > /tmp/hw-matrix.out

if [ "$1" = "--markdown" ]; then
	echo "| Компонент | Статус | Детали |"
	echo "|---|---|---|"
	awk -F'|' '$1=="PASS"{printf "| %s | **OK** | %s |\n",$2,$3}
	            $1=="FAIL"{printf "| %s | **FAIL** | %s |\n",$2,$3}
	            $1=="SKIP"{printf "| %s | skip | %s |\n",$2,$3}' /tmp/hw-matrix.out
else
	awk -F'|' '$1=="PASS"{printf "  OK   %-18s %s\n",$2,$3}
	            $1=="FAIL"{printf " FAIL  %-18s %s\n",$2,$3}
	            $1=="SKIP"{printf " skip  %-18s %s\n",$2,$3}' /tmp/hw-matrix.out
fi

p=$(grep -c '^PASS' /tmp/hw-matrix.out)
f=$(grep -c '^FAIL' /tmp/hw-matrix.out)
s=$(grep -c '^SKIP' /tmp/hw-matrix.out)
echo
echo "$p passed, $f failed, $s skipped" >&2
[ "$f" -eq 0 ]
