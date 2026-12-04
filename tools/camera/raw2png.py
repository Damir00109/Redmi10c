#!/usr/bin/env python3
"""Convert packed RAW10 frames from raincam into a preview PNG.

Supports the two packed formats used by the Redmi 10C cameras:

  SGRBG10P  rear (S5KJN1) and front (Hi556) Bayer
  Y10P      depth (OV02B1B) mono

The Bayer path does a 2x2 box demosaic (half resolution), gray-world
white balance and gamma; it is a preview, not a colour-managed ISP.
"""

import argparse
import sys

import numpy as np
from PIL import Image

# top-left, top-right, bottom-left, bottom-right colour of the 2x2 block
BAYER_PHASES = {
    "SGRBG10": ("G", "R", "B", "G"),
    "SRGGB10": ("R", "G", "G", "B"),
    "SBGGR10": ("B", "G", "G", "R"),
    "SGBRG10": ("G", "B", "R", "G"),
}


def unpack_raw10(buf: bytes) -> np.ndarray:
    """5 bytes -> 4 pixels; low 2 bits packed in the fifth byte."""
    a = np.frombuffer(buf, dtype=np.uint8)
    a = a[: (len(a) // 5) * 5].reshape(-1, 5).astype(np.uint32)
    p = np.empty((len(a), 4), dtype=np.uint32)
    p[:, 0] = (a[:, 0] << 2) | (a[:, 4] & 0x3)
    p[:, 1] = (a[:, 1] << 2) | ((a[:, 4] >> 2) & 0x3)
    p[:, 2] = (a[:, 2] << 2) | ((a[:, 4] >> 4) & 0x3)
    p[:, 3] = (a[:, 3] << 2) | ((a[:, 4] >> 6) & 0x3)
    return p.reshape(-1)


def normalise(im: np.ndarray, lo_pct: float = 0.5, hi_pct: float = 99.5,
              gamma: float = 0.7) -> np.ndarray:
    lo, hi = np.percentile(im, [lo_pct, hi_pct])
    if hi <= lo:
        hi = lo + 1
    out = np.clip((im.astype(np.float32) - lo) / (hi - lo), 0, 1)
    out = out ** gamma
    return (out * 255).astype(np.uint8)


def mono_preview(px: np.ndarray, width: int, height: int) -> np.ndarray:
    im = px[: width * height].reshape(height, width).astype(np.float32)
    return normalise(im)


def bayer_preview(px: np.ndarray, width: int, height: int,
                  pattern: str) -> np.ndarray:
    if pattern not in BAYER_PHASES:
        raise SystemExit(f"unsupported Bayer pattern {pattern!r}")
    im = px[: width * height].reshape(height, width).astype(np.float32)

    # 2x2 box demosaic.
    h2, w2 = height // 2, width // 2
    im = im[: h2 * 2, : w2 * 2]
    blocks = im.reshape(h2, 2, w2, 2)
    tl, tr = blocks[:, 0, :, 0], blocks[:, 0, :, 1]
    bl, br = blocks[:, 1, :, 0], blocks[:, 1, :, 1]

    rgb = {}
    for colour, plane in zip(BAYER_PHASES[pattern], (tl, tr, bl, br)):
        rgb.setdefault(colour, []).append(plane)
    r = sum(rgb["R"]) / len(rgb["R"]) if rgb.get("R") else np.zeros_like(tl)
    g = sum(rgb["G"]) / len(rgb["G"]) if rgb.get("G") else np.zeros_like(tl)
    b = sum(rgb["B"]) / len(rgb["B"]) if rgb.get("B") else np.zeros_like(tl)

    # Black level from the darkest percentile, then gray-world WB.
    black = min(np.percentile(c, 0.5) for c in (r, g, b))
    r, g, b = (np.maximum(c - black, 1e-3) for c in (r, g, b))
    rm, gm, bm = r.mean(), g.mean(), b.mean()
    if rm > 0 and bm > 0:
        r *= gm / rm
        b *= gm / bm

    out = np.stack([normalise(r, gamma=0.45),
                    normalise(g, gamma=0.45),
                    normalise(b, gamma=0.45)], axis=-1)
    return out


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("input")
    ap.add_argument("output")
    ap.add_argument("--width", type=int, required=True)
    ap.add_argument("--height", type=int, required=True)
    ap.add_argument("--pattern", default="SGRBG10",
                    choices=sorted(BAYER_PHASES) + ["Y10"])
    ap.add_argument("--frame", type=int, default=0,
                    help="frame index for multi-frame raw files")
    args = ap.parse_args()

    data = open(args.input, "rb").read()
    frame_bytes = args.width * args.height * 10 // 8
    if len(data) < frame_bytes:
        raise SystemExit(f"short file: {len(data)} < {frame_bytes}")
    off = args.frame * frame_bytes
    if off + frame_bytes > len(data):
        raise SystemExit(f"frame {args.frame} out of range")
    px = unpack_raw10(data[off:off + frame_bytes])

    if args.pattern == "Y10":
        out = mono_preview(px, args.width, args.height)
    else:
        out = bayer_preview(px, args.width, args.height, args.pattern)

    Image.fromarray(out).save(args.output)
    print(f"{args.output}: {out.shape[1]}x{out.shape[0]} "
          f"(frame {args.frame}, {frame_bytes} bytes)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
