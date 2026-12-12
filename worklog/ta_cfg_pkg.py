#!/usr/bin/env python3
"""Build a Silead TA UPDATE_CFG (0x1a) package.

Format (reconstructed from sileadta, 2026-12-10):
  u32 total_len
  u32 magic = 0x511EADCF
  records:
    u32 rec_size = 12 + payload_len
    u32 field_id
    u32 payload_len
    u8  payload[payload_len]

Field map (verified by disassembly, see 2026-12-10-cfg-fields.md):
  0x64000004 -> cfg+0x190 (max template size, u32)
  0x64000007 -> cfg+0x1a0 (threshold 0, u8)
  0x64000008 -> cfg+0x1a1 (threshold 1, u8)
  0x6400000F -> cfg+0x1b4 (use_extern_template_buf, u32 bit0)

All fields require payload_len == 4 (parser reads a dword and stores
byte/half/word).  Earlier notes had an off-by-one in the field numbers
(06/07/0E); the correct ones are 07/08/0F.
"""
import argparse
import struct

MAGIC = 0x511EADCF
F_MAX_TPL = 0x64000004
F_THR0 = 0x64000007   # cfg+0x1a0
F_THR1 = 0x64000008   # cfg+0x1a1
F_EXTERN = 0x6400000F


def build(records):
    body = bytearray()
    body += struct.pack("<II", 0, MAGIC)
    for field, value in records:
        payload = struct.pack("<I", value & 0xFFFFFFFF)
        body += struct.pack("<III", 12 + len(payload), field, len(payload))
        body += payload
    struct.pack_into("<I", body, 0, len(body))
    return bytes(body)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--thr0", type=lambda x: int(x, 0), default=None,
                    help="cfg+0x1a0 value (byte), field 0x64000007")
    ap.add_argument("--thr1", type=lambda x: int(x, 0), default=None,
                    help="cfg+0x1a1 value (byte), field 0x64000008")
    ap.add_argument("--extern", type=lambda x: int(x, 0), default=None,
                    help="use_extern_template_buf bit0, field 0x6400000F")
    ap.add_argument("--max-tpl", type=lambda x: int(x, 0), default=None,
                    help="max template size (u32), field 0x64000004")
    ap.add_argument("--out", default="update_cfg.bin")
    args = ap.parse_args()

    recs = []
    if args.thr0 is not None:
        recs.append((F_THR0, args.thr0))
    if args.thr1 is not None:
        recs.append((F_THR1, args.thr1))
    if args.extern is not None:
        recs.append((F_EXTERN, args.extern))
    if args.max_tpl is not None:
        recs.append((F_MAX_TPL, args.max_tpl))
    if not recs:
        ap.error("nothing to write")
    data = build(recs)
    with open(args.out, "wb") as f:
        f.write(data)
    print("wrote %s (%d bytes)" % (args.out, len(data)))
    print(data.hex(" "))


if __name__ == "__main__":
    main()
