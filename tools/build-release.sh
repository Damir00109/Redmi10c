#!/usr/bin/env bash
# build-release.sh — собрать полный релиз из чистого дерева.
#
#   tools/build-release.sh
#
# Результат в dist/:
#   boot-linux.img                 ядро 7.3 + pivot-initramfs (слот b)
#   boot-display-console-rescue.img rescue-консоль
#   linux_rootfs.sparse.img        Ubuntu 26.04 для раздела cust
#   sha256sums.txt
#
# Требуется интернет (клон ядра/busybox/tinyalsa, apt в chroot), sudo без
# пароля (rootfs-сборка) и binfmt qemu-aarch64 с флагом F.
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
JOBS="${JOBS:-$(nproc)}"
KERN_OUT="$ROOT/out/build/linux-7.3"
DIST="$ROOT/dist"
MAKE_ARCH=(ARCH=arm64 CROSS_COMPILE=aarch64-linux-gnu-)

cd "$ROOT"

# sudo-сборки прошлых запусков оставляют out/ и rootfs/out/ root:root.
# Сборка ядра идёт от текущего пользователя.
me="$(id -u):$(id -g)"
[ -w "$ROOT/out" ] || sudo chown -R "$me" "$ROOT/out"
[ -w "$ROOT/rootfs" ] || sudo chown -R "$me" "$ROOT/rootfs"

echo "=== [1/4] ядро + rescue-образ ==="
./build.sh

echo "=== [2/4] модули ядра ==="
make -C out/src/linux O="$KERN_OUT" "${MAKE_ARCH[@]}" modules -j"$JOBS"
make -C out/src/linux O="$KERN_OUT" "${MAKE_ARCH[@]}" \
	INSTALL_MOD_PATH="$KERN_OUT" modules_install

echo "=== [3/4] Ubuntu rootfs (chroot apt) ==="
sudo env REDMI="$ROOT" bash rootfs/build-rootfs.sh
# pack-boot-linux.sh пишет в rootfs/out от текущего пользователя
sudo chown -R "$me" "$ROOT/rootfs/out"

echo "=== [4/4] boot-linux.img + dist ==="
REDMI="$ROOT" bash rootfs/tools/pack-boot-linux.sh

mkdir -p "$DIST"
cp out/boot-display-console-rescue.img "$DIST/"
cp rootfs/out/boot-linux.img "$DIST/"
cp rootfs/out/linux_rootfs.sparse.img "$DIST/"
[ -f out/SHA256SUMS ] && cp out/SHA256SUMS "$DIST/rescue-sha256.txt" || true
( cd "$DIST" && sha256sum boot-linux.img boot-display-console-rescue.img \
	linux_rootfs.sparse.img > sha256sums.txt )

echo
ls -lh "$DIST"
echo "OK: dist/ готов"
