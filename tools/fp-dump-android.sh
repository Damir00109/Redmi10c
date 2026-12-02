#!/bin/bash
# fp-dump-android.sh — collect fingerprint-related state from Android.
#
# The device must be booted into Android with Magisk root (adb shell su works).
# Output: /tmp/fp-dump-<date>.tar.gz with kernel logs, sysfs, debugfs pinctrl,
# regulators, clocks and the silead_fp driver state.  No MMIO pokes: TLMM is
# read through debugfs/pinctrl so a powered-down block can never hang the SoC.
set -u
ADB=${ADB:-adb}
DATE=$(date +%Y%m%d-%H%M%S)
OUT=/tmp/fp-dump-$DATE
mkdir -p "$OUT"

$ADB get-state >/dev/null 2>&1 || { echo "no adb device" >&2; exit 1; }

cat > "$OUT/fp-dump-device.sh" <<'EOF'
#!/system/bin/sh
mount -t debugfs none /sys/kernel/debug 2>/dev/null
echo "##### uname / props #####"
uname -a
getprop | grep -iE "finger|silead|fp_|qsee" | sort
echo
echo "##### dmesg #####"
dmesg | grep -iE "silead|finger|qsee|qseecom|trustzone|spi_geni|qup|gpio-83|gpio-100|gpio-104"
echo
echo "##### interrupts #####"
cat /proc/interrupts | grep -iE "silead|msmgpio|qup|qsee"
echo
echo "##### devices #####"
ls -l /dev/silead_fp /dev/qseecom /dev/tee0 /dev/teepriv0 2>&1
echo
echo "##### platform devices #####"
for d in /sys/bus/platform/devices/*silead* /sys/bus/platform/devices/*finger*; do
	[ -e "$d" ] || continue
	echo "== $d"
	for f in "$d"/*; do
		[ -f "$f" ] || continue
		printf '%s: ' "$(basename "$f")"
		cat "$f" 2>/dev/null | head -c 200
		echo
	done
done
echo
echo "##### spi devices #####"
for d in /sys/bus/spi/devices/*; do
	[ -e "$d" ] || continue
	case "$(cat "$d/modalias" 2>/dev/null)" in
		*spi:silead*|*silead*) echo "== $d"; cat "$d/modalias"; ls -l "$d" | head;;
	esac
done
echo
echo "##### pinctrl (gpio 83/100/104) #####"
for p in /sys/kernel/debug/pinctrl/*/pinconf-pins; do
	[ -f "$p" ] || continue
	echo "== $p"
	grep -E "pin (83|100|104) " "$p"
done
grep -E "gpio-(83|100|104)" /sys/kernel/debug/gpio 2>/dev/null
echo
echo "##### regulators / clocks #####"
grep -iE "l9|silead" /sys/kernel/debug/regulator/regulator_summary 2>/dev/null | head -20
grep -iE "qup|spi" /sys/kernel/debug/clk/clk_summary 2>/dev/null | head -20
echo
echo "##### selinux #####"
ls -Z /dev/silead_fp /sys/bus/platform/devices/*silead* 2>&1
EOF

$ADB push "$OUT/fp-dump-device.sh" /data/local/tmp/fp-dump-device.sh >/dev/null 2>&1 || {
	echo "adb push failed" >&2; exit 1; }
$ADB shell 'su -c "chmod 755 /data/local/tmp/fp-dump-device.sh && /data/local/tmp/fp-dump-device.sh"' \
	> "$OUT/fp-dump.txt" 2>&1
$ADB pull /data/local/tmp/fp-dump-device.sh "$OUT/" >/dev/null 2>&1
$ADB shell 'su -c "cat /sys/kernel/debug/gpio"' > "$OUT/gpio.txt" 2>&1

tar -C /tmp -czf "$OUT.tar.gz" "fp-dump-$DATE"
echo "saved: $OUT.tar.gz"
