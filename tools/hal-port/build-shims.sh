#!/bin/sh
# Build bionic libion.so and libQSEEComAPI.so shims.
# Uses host glibc headers (simple libc ABI only) and links against the
# bionic libc.so from the chroot.  Avoids the bionic-uapi header mess.
set -eu
R=${R:-/tmp/opencode/bionicroot}
CLANG=${CLANG:-/usr/bin/clang}
HERE=$(dirname "$0")

"$CLANG" --target=aarch64-linux-android36 -fPIC -shared -nostdlib -isystem /usr/include/aarch64-linux-gnu -U_FORTIFY_SOURCE -D_FORTIFY_SOURCE=0 \
	-o "$R/vendor/lib64/libion.so" "$HERE/ion_shim.c" \
	-L"$R/system/lib64" -lc
"$CLANG" --target=aarch64-linux-android36 -fPIC -shared -nostdlib -isystem /usr/include/aarch64-linux-gnu -U_FORTIFY_SOURCE -D_FORTIFY_SOURCE=0 \
	-o "$R/vendor/lib64/libQSEEComAPI.so" "$HERE/qseecom_shim.c" \
	-L"$R/system/lib64" -lc
cp "$R/vendor/lib64/libion.so" "$R/system/lib64/libion.so"
echo "shims built"
"$CLANG" --target=aarch64-linux-android36 -fPIC -shared -nostdlib \
	-isystem /usr/include/aarch64-linux-gnu -U_FORTIFY_SOURCE -D_FORTIFY_SOURCE=0 \
	-o "$R/vendor/lib64/libioctl_shim.so" "$HERE/ioctl_shim.c" \
	-L"$R/system/lib64" -lc
