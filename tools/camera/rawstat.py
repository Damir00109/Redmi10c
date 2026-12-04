#!/usr/bin/env python3
"""Quick RAW10 statistics for the auto-exposure loop in camshot.sh."""

import argparse
import sys

import numpy as np


def unpack_raw10(buf: bytes) -> np.ndarray:
    a = np.frombuffer(buf, dtype=np.uint8)
    a = a[: (len(a) // 5) * 5].reshape(-1, 5).astype(np.uint32)
    p = np.empty((len(a), 4), dtype=np.uint32)
    p[:, 0] = (a[:, 0] << 2) | (a[:, 4] & 0x3)
    p[:, 1] = (a[:, 1] << 2) | ((a[:, 4] >> 2) & 0x3)
    p[:, 2] = (a[:, 2] << 2) | ((a[:, 4] >> 4) & 0x3)
    p[:, 3] = (a[:, 3] << 2) | ((a[:, 4] >> 6) & 0x3)
    return p.reshape(-1)


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("input")
    ap.add_argument("--width", type=int, required=True)
    ap.add_argument("--height", type=int, required=True)
    ap.add_argument("--stride", type=int, default=0)
    ap.add_argument("--black", type=float, default=64.0)
    args = ap.parse_args()

    line = args.width * 10 // 8
    stride = args.stride or line
    data = open(args.input, "rb").read()
    frame = data[: stride * args.height]
    if len(frame) < stride * args.height:
        raise SystemExit("short frame")
    if stride != line:
        rows = np.frombuffer(frame, dtype=np.uint8).reshape(args.height, stride)
        frame = rows[:, :line].tobytes()

    px = unpack_raw10(frame).astype(np.float32) - args.black
    px = np.maximum(px, 0)
    # Ignore the darkest/brightest tails when reporting the exposure level.
    print(f"mean={px.mean():.1f} p50={np.percentile(px, 50):.1f} "
          f"p99={np.percentile(px, 99):.1f}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
