#!/usr/bin/env python3
"""Convert packed RAW10 frames from raincam into a preview PNG.

RAW10 layout: 5 bytes -> 4 pixels (four high bytes followed by four 2-bit
low fields), which is what V4L2_PIX_FMT_SGRBG10P/Y10P use.

Bayer path: black-level subtraction, bilinear demosaic (scipy), gray-world
white balance, mild saturation, auto-levels and gamma.  It is a preview,
not a calibrated ISP; the sensor EEPROM calibration is not applied yet.
"""

import argparse
import sys

import numpy as np
from PIL import Image
from scipy.ndimage import convolve

# top-left, top-right, bottom-left, bottom-right colour of the 2x2 block
BAYER_PHASES = {
    "SGRBG10": ("G", "R", "B", "G"),
    "SRGGB10": ("R", "G", "G", "B"),
    "SBGGR10": ("B", "G", "G", "R"),
    "SGBRG10": ("G", "B", "R", "G"),
}


def unpack_raw10(buf: bytes) -> np.ndarray:
    a = np.frombuffer(buf, dtype=np.uint8)
    a = a[: (len(a) // 5) * 5].reshape(-1, 5).astype(np.uint32)
    p = np.empty((len(a), 4), dtype=np.uint32)
    p[:, 0] = (a[:, 0] << 2) | (a[:, 4] & 0x3)
    p[:, 1] = (a[:, 1] << 2) | ((a[:, 4] >> 2) & 0x3)
    p[:, 2] = (a[:, 2] << 2) | ((a[:, 4] >> 4) & 0x3)
    p[:, 3] = (a[:, 3] << 2) | ((a[:, 4] >> 6) & 0x3)
    return p.reshape(-1)


def _box3(a: np.ndarray) -> np.ndarray:
    return convolve(a, np.ones((3, 3), dtype=np.float32), mode="mirror")


def demosaic(im: np.ndarray, pattern: str) -> np.ndarray:
    """Bilinear demosaic; returns HxWx3 float32 in raw units."""
    h, w = im.shape
    phases = np.empty((h, w), dtype="U1")
    tl, tr, bl, br = BAYER_PHASES[pattern]
    phases[0::2, 0::2] = tl
    phases[0::2, 1::2] = tr
    phases[1::2, 0::2] = bl
    phases[1::2, 1::2] = br

    out = np.empty((h, w, 3), dtype=np.float32)
    for idx, colour in enumerate("RGB"):
        known = (phases == colour).astype(np.float32)
        # A 3x3 box over the known samples is the classic bilinear
        # interpolation stencil for a Bayer CFA.
        out[..., idx] = _box3(im * known) / np.maximum(_box3(known), 1e-6)
    return out


def auto_levels(rgb: np.ndarray, lo_pct=0.5, hi_pct=99.5) -> np.ndarray:
    luma = rgb.mean(axis=2)
    lo, hi = np.percentile(luma, [lo_pct, hi_pct])
    if hi <= lo:
        hi = lo + 1
    return np.clip((rgb - lo) / (hi - lo), 0, 1)


def bayer_preview(px: np.ndarray, width: int, height: int, pattern: str,
                  black: float, wb: str, sat: float, levels: bool) -> np.ndarray:
    im = px[: width * height].reshape(height, width).astype(np.float32)
    rgb = demosaic(im, pattern)

    # Black level (sensor pedestal is around 64 in 10-bit units).
    rgb = np.maximum(rgb - black, 0.0)

    # White balance: gray-world by default, optional explicit R,G,B gains.
    if wb == "gray":
        # Robust gray-world: ignore black and near-clipped pixels so a bright
        # window or a dark corner does not skew the channel gains.
        flat = rgb.reshape(-1, 3)
        luma = flat.mean(axis=1)
        hi = np.percentile(luma, 99.0)
        mask = (luma > max(black * 2.0, 8.0)) & (luma < hi * 0.98)
        sel = flat[mask] if mask.any() else flat
        means = sel.mean(axis=0)
        gains = means[1] / np.maximum(means, 1e-6)
    else:
        gains = np.array([float(x) for x in wb.split(",")], dtype=np.float32)
    gains = np.clip(gains, 0.25, 6.0)
    rgb *= gains

    if levels:
        rgb = auto_levels(rgb)
    else:
        rgb = np.clip(rgb / 1023.0, 0, 1)

    # Mild saturation around luma; no calibrated CCM yet.
    luma = rgb.mean(axis=2, keepdims=True)
    rgb = np.clip(luma + sat * (rgb - luma), 0, 1)

    # Display gamma.
    rgb = np.power(rgb, 1.0 / 2.2)
    return (rgb * 255.0 + 0.5).astype(np.uint8)


def mono_preview(px: np.ndarray, width: int, height: int) -> np.ndarray:
    im = px[: width * height].reshape(height, width).astype(np.float32)
    lo, hi = np.percentile(im, [0.5, 99.5])
    if hi <= lo:
        hi = lo + 1
    out = np.clip((im - lo) / (hi - lo), 0, 1) ** 0.7
    return (out * 255.0 + 0.5).astype(np.uint8)


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("input")
    ap.add_argument("output")
    ap.add_argument("--width", type=int, required=True)
    ap.add_argument("--height", type=int, required=True)
    ap.add_argument("--pattern", default="SGRBG10",
                    choices=sorted(BAYER_PHASES) + ["Y10"])
    ap.add_argument("--frame", type=int, default=0)
    ap.add_argument("--stride", type=int, default=0,
                    help="bytes per line in the file (0 = packed width)")
    ap.add_argument("--black", type=float, default=64.0)
    ap.add_argument("--wb", default="gray",
                    help="'gray' or manual 'r,g,b' gains")
    ap.add_argument("--sat", type=float, default=1.15)
    ap.add_argument("--no-levels", action="store_true")
    args = ap.parse_args()

    data = open(args.input, "rb").read()
    packed_line = args.width * 10 // 8
    stride = args.stride or packed_line
    frame_bytes = stride * args.height
    if len(data) < frame_bytes:
        raise SystemExit(f"short file: {len(data)} < {frame_bytes}")
    off = args.frame * frame_bytes
    if off + frame_bytes > len(data):
        raise SystemExit(f"frame {args.frame} out of range")
    frame = data[off:off + frame_bytes]
    if stride != packed_line:
        # VFE pads each line to a 32/64-bit boundary (rear S5KJN1 has
        # 5104-byte lines for 4080 pixels).  Unpack line by line.
        rows = np.frombuffer(frame, dtype=np.uint8).reshape(args.height, stride)
        frame = rows[:, :packed_line].tobytes()
    px = unpack_raw10(frame)

    if args.pattern == "Y10":
        out = mono_preview(px, args.width, args.height)
    else:
        out = bayer_preview(px, args.width, args.height, args.pattern,
                            args.black, args.wb, args.sat, not args.no_levels)

    Image.fromarray(out).save(args.output)
    print(f"{args.output}: {out.shape[1]}x{out.shape[0]} "
          f"(frame {args.frame}, {frame_bytes} bytes)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
