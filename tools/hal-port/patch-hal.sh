#!/bin/sh
# Apply the two userspace patches needed by the vendor Silead HAL port.
#
#  1) libsl_fp_impl.so @0x3f6c4 (vaddr 0x466c4): the internal ION
#     allocator calls ioctl(fd, 0x62004008) on a memfd.  In bionic the
#     call cannot be interposed, so patch `bl ioctl@plt` to `mov w0,#0`.
#  2) libsl_fp_impl.so @0x2ca20 (vaddr 0x33a20): enroll verifies the
#     keymaster challenge before entering the enroll state.  Without the
#     keymaster TA in the chroot this always fails; patch the call to
#     silfp_impl_verify_enroll_challenge to `mov w0,#0` so the TA-side
#     enroll (0x07/0x02/0x08/0x09) can be exercised.
#
# Usage: patch-hal.sh /tmp/bionicroot/vendor/lib64/libsl_fp_impl.so
set -eu

SO=${1:?usage: patch-hal.sh <libsl_fp_impl.so>}

python3 - "$SO" <<'PY'
import sys

path = sys.argv[1]
b = bytearray(open(path, "rb").read())
patches = [
    (0x3f6c4, "c749ff97", "00008052", "ION ioctl"),
    (0x2ca20, "e495ff97", "00008052", "enroll challenge verify"),
]
for off, old, new, name in patches:
    cur = b[off:off + 4].hex()
    if cur == new:
        print(f"{name}: already patched")
        continue
    if cur != old:
        raise SystemExit(f"{name}: unexpected bytes at {off:#x}: {cur}")
    b[off:off + 4] = bytes.fromhex(new)
    print(f"{name}: patched at {off:#x}")
open(path, "wb").write(b)
PY
