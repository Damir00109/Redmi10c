#!/bin/sh
# Retry booting the camera bring-up image while the phone is stuck in
# fastboot.  Run by the automation in the agent session; safe to delete.
IMG=/mnt/128/Redmi10c/rootfs/out/boot-linux.img
LOG=/tmp/phone-recover.log

if adb get-state 2>/dev/null | grep -q device; then
	echo "$(date -Is) adb already up" >> "$LOG"
	exit 0
fi

if timeout 5 fastboot devices 2>/dev/null | grep -q fastboot; then
	echo "$(date -Is) fastboot present, trying boot" >> "$LOG"
	timeout 45 fastboot boot "$IMG" >> "$LOG" 2>&1
fi
