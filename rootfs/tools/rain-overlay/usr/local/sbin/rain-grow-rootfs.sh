#!/bin/sh
# Grow the ext4 root filesystem to the size of the cust partition.
#
# The flashed image is deliberately smaller than cust (~1.8 GiB vs ~19 GiB).
# resize2fs can grow ext4 while it is mounted read-write, and it is a no-op
# when the filesystem already fills the partition.
#
# /dev/disk/by-partlabel/cust is created by udev; on a cold boot it can lag
# behind the unit start, so wait for it and fall back to /dev/sda8 (cust is
# always sda8 on this board).
set -u

dev=""
i=0
while [ "$i" -lt 60 ]; do
	dev="$(readlink -f /dev/disk/by-partlabel/cust 2>/dev/null || true)"
	[ -b "$dev" ] && break
	dev=/dev/sda8
	[ -b "$dev" ] && break
	dev=""
	i=$((i + 1))
	sleep 1
done

if [ -z "$dev" ]; then
	echo "rain-grow-rootfs: cust block device not found" >&2
	exit 0
fi

before="$(df -h / | awk 'NR==2 {print $2" used "$3}')"
echo "rain-grow-rootfs: $dev ($before) -> resize2fs"
/sbin/resize2fs "$dev"
echo "rain-grow-rootfs: now $(df -h / | awk 'NR==2 {print $2" used "$3}')"
