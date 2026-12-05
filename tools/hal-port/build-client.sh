#!/bin/sh
# Build a bionic aarch64 client (no NDK: LOS prebuilt clang + bionic
# headers + crtbegin/crtend from out/soong).
set -eu

LOS=${LOS:-/mnt/931/LIneageOS/los24}
FOG=${FOG:-$LOS/out/target/product/fog}
R=${R:-/tmp/opencode/bionicroot}
SRC=${1:-$(dirname "$0")/initcall.c}
OUT=${2:-/tmp/opencode/halport/client}

CLANG=$LOS/prebuilts/clang/host/linux-x86/clang-r596125/bin/clang
CRTB=$LOS/out/soong/.intermediates/bionic/libc/crtbegin_dynamic/android_arm64_armv8-a_cortex-a73_apex36/crtbegin_dynamic.o
CRTE=$LOS/out/soong/.intermediates/bionic/libc/crtend_android/android_arm64_armv8-a_cortex-a73_apex36/crtend_android.o

OBJ=/tmp/opencode/halport/client.o
mkdir -p "$(dirname "$OUT")" "$(dirname "$OBJ")"

"$CLANG" --target=aarch64-linux-android36 -fPIE -c \
	-I"$LOS/bionic/libc/include" \
	-I"$LOS/bionic/libc/arch-arm64/include" \
	-I"$LOS/bionic/libc/kernel/uapi" \
	-I"$LOS/bionic/libc/kernel/uapi/asm-arm64" \
	"$SRC" -o "$OBJ"

"$CLANG" --target=aarch64-linux-android36 -fPIE -pie -nostdlib \
	-o "$OUT" "$CRTB" "$OBJ" "$CRTE" \
	-Wl,-dynamic-linker,/system/bin/linker64 \
	-L"$R/system/lib64" -lc -ldl

echo "$OUT"
