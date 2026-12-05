#!/bin/sh
# Assemble a bionic chroot from the LineageOS build tree so the vendor
# Silead HAL can be run against the mainline kernel.
set -eu

LOS=${LOS:-/mnt/931/LIneageOS/los24}
FOG=${FOG:-$LOS/out/target/product/fog}
R=${R:-/tmp/opencode/bionicroot}
VENDOR=${VENDOR:-/mnt/vendor2/lib64}

rm -rf "$R"
mkdir -p "$R/apex/com.android.runtime/bin" "$R/apex/com.android.runtime/lib64" \
	"$R/system/lib64" "$R/system/bin" "$R/vendor/lib64" \
	"$R/linkerconfig" "$R/apeximg" "$R/apex_mnt"

# 1. Runtime APEX (libc/libm/libdl/linker64)
unzip -o -q "$FOG/system/apex/com.android.runtime.apex" \
	apex_payload.img -d "$R/apeximg"
sudo mount -o loop,ro "$R/apeximg/apex_payload.img" "$R/apex_mnt"
cp -a "$R/apex_mnt/bin/." "$R/apex/com.android.runtime/bin/"
cp -a "$R/apex_mnt/lib64/." "$R/apex/com.android.runtime/lib64/"
sudo umount "$R/apex_mnt"

ln -sf /apex/com.android.runtime/bin/linker64 "$R/system/bin/linker64"
cp -a "$R/apex/com.android.runtime/lib64/bionic/"*.so "$R/system/lib64/"
rm -f "$R/system/lib64/libc++.so"
cp -L "$FOG/system/lib64/libc++.so" "$R/system/lib64/libc++.so"

# 2. System libs (dereference real files; dangling apex symlinks skipped)
for f in "$FOG"/system/lib64/*.so; do
	cp -L "$f" "$R/system/lib64/" 2>/dev/null || true
done

# libbase lives in an apex image in this tree
cp -L "$LOS/out/soong/.intermediates/packages/modules/adb/apex/com.android.adbd/android_common_com.android.adbd/image.apex/lib64/libbase.so" \
	"$R/system/lib64/libbase.so" 2>/dev/null || true

# 3. Vendor HAL + QSEECom API (will be replaced by the shim later)
cp -L "$VENDOR/libsl_fp_impl.so" "$VENDOR/libQSEEComAPI.so" \
	"$VENDOR/libslimclient.so" "$R/vendor/lib64/" 2>/dev/null || true
mkdir -p "$R/vendor/lib64/hw"
cp -L "$VENDOR/hw/fingerprint.silead.default.so" \
	"$R/vendor/lib64/hw/" 2>/dev/null || true

# TA images (path the HAL tries first).  TA_DIR holds the pulled
# sileadta.mdt + sileadta.b0* from /lib/firmware/fp.
TA_DIR=${TA_DIR:-/tmp/opencode/ta}
mkdir -p "$R/vendor/firmware_mnt/image"
if [ -d "$TA_DIR" ]; then
	cp -L "$TA_DIR"/sileadta.* "$R/vendor/firmware_mnt/image/" 2>/dev/null || true
fi

# 4. Smoke-test binary
cp -L "$FOG/system/bin/toybox" "$R/system/bin/toybox" 2>/dev/null || true

tar cf "$(dirname "$R")/$(basename "$R").tar" -C "$(dirname "$R")" "$(basename "$R")"
echo "bionic root: $R"
