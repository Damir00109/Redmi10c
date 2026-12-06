#!/usr/bin/env python3
"""Build the 1016-byte tpl that this HAL's storage loader accepts.

The vendor HAL (libsl_fp_impl.so, `silfp_storage_get_idlist` ->
0x40e80) accepts only two sizes: 0x3f8 (1016, current format) and
0x3cc (972, legacy).  The tpl written by the current vendor HAL on
Android is 980 bytes (972-byte struct + 8 bytes), which this loader
treats as invalid and resets, so it never reads the f<id>.dat files.

This script takes the 980-byte file and rebuilds the 1016-byte layout:
the first 980 bytes (record array + trailer) are kept, the rest is
zero, and the 32-bit checksum at +0x3f4 is recomputed the same way the
HAL does it (sum of even bytes + sum of odd bytes over 0..0x3f3, fold
to 16 bits, bitwise NOT).

Usage: make-tpl1016.py <silead.tpl> <out.bin>
"""
import sys

d = open(sys.argv[1], "rb").read()
if len(d) > 1016:
    raise SystemExit(f"input too large: {len(d)}")
b = bytearray(1016)
b[:len(d)] = d

s = sum(b[0:0x3f4:2]) + sum(b[1:0x3f4:2])
while s >> 16:
    s = (s & 0xffff) + (s >> 16)
b[0x3f4:0x3f8] = ((~s) & 0xffffffff).to_bytes(4, "little")

open(sys.argv[2], "wb").write(b)
print(f"{sys.argv[2]}: {len(b)} bytes, id@8={int.from_bytes(b[8:12], 'little'):#x}, "
      f"size@c={int.from_bytes(b[12:16], 'little')}")
