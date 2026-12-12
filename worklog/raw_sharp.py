#!/usr/bin/env python3
"""Relative focus (sharpness) metric for packed RAW10 frames.

Usage: raw_sharp.py FILE --width W --height H [--stride S] [--crop N]
Prints gradient energy on a center crop; higher = sharper.
"""
import argparse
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
    ap.add_argument("--crop", type=int, default=1200)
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

    px = unpack_raw10(frame).astype(np.float32).reshape(args.height, args.width)
    c = args.crop
    y0 = max(0, (args.height - c) // 2)
    x0 = max(0, (args.width - c) // 2)
    crop = px[y0:y0 + c, x0:x0 + c]
    dx = np.abs(np.diff(crop, axis=1)).mean()
    dy = np.abs(np.diff(crop, axis=0)).mean()
    print(f"mean={crop.mean():.1f} grad_x={dx:.2f} grad_y={dy:.2f} score={dx + dy:.2f}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
