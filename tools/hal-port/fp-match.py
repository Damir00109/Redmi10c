#!/usr/bin/env python3
"""Userspace fingerprint matcher for the Silead sensor on Redmi 10C.

Live 64x64 frames are obtained through the vendor HAL's debug dump:
`silfp_impl_set_capture_dump_flag(4)` makes the HAL copy the captured
image into globals that tools/hal-port/authcall.c reads from
/proc/self/mem (`authcall authdump` / `authcall twice`).

The matcher high-passes the frame (fingerprint ridges, not the slow
illumination gradient) and searches shifts +/-20 px and rotations
+/-20 deg.  Calibrated on 2026-12-09: same finger 0.66-0.75, different
fingers 0.14-0.16.

Commands
--------
    fp-match.py compare a.raw b.raw
    fp-match.py enroll <name>
    fp-match.py verify <name> [--threshold T]

Capture requires the bionic chroot in /tmp/bionicroot (see
tools/hal-port/README.md).  The user taps once when the tool asks.
"""
import math
import os
import subprocess
import sys
import time

import numpy as np

W = H = 64
FRAME = W * H
DEFAULT_THRESHOLD = 0.45
STORE = os.path.expanduser("~/.local/share/silead-fp")
CHROOT = "/tmp/bionicroot"

# Gaussian low-pass kernel for the high-pass filter (freq domain).
_ky = np.fft.fftfreq(H)[:, None]
_kx = np.fft.fftfreq(W)[None, :]
_GAUSS = np.exp(-2 * (math.pi ** 2) * (2.0 ** 2) * (_kx ** 2 + _ky ** 2))
_yy, _xx = np.mgrid[0:H, 0:W]


def load(path):
    with open(path, "rb") as f:
        d = f.read()
    if len(d) != FRAME:
        raise SystemExit(f"{path}: expected {FRAME} bytes, got {len(d)}")
    return np.frombuffer(d, dtype=np.uint8).reshape(H, W).astype(np.float64)


def highpass(img):
    return img - np.real(np.fft.ifft2(np.fft.fft2(img) * _GAUSS))


def _rotate(img, angle):
    th = math.radians(angle)
    c, s = math.cos(th), math.sin(th)
    cx = cy = (W - 1) / 2
    xs = (_xx - cx) * c + (_yy - cy) * s + cx
    ys = -(_xx - cx) * s + (_yy - cy) * c + cy
    valid = (xs >= 0) & (xs <= W - 1) & (ys >= 0) & (ys <= H - 1)
    xi = np.clip(xs.astype(int), 0, W - 1)
    yi = np.clip(ys.astype(int), 0, H - 1)
    return img[yi, xi], valid


def _ncc(a, b):
    av = a - a.mean()
    bv = b - b.mean()
    d = math.sqrt((av * av).sum() * (bv * bv).sum())
    return float((av * bv).sum() / d) if d else -2.0


def best_match(a, b):
    """Return (ncc, dx, dy, angle) over shifts +/-20 px and rotations +/-20 deg."""
    a = highpass(a)
    b = highpass(b)
    best = (-2.0, 0, 0, 0)
    for ang in range(-20, 21, 5):
        br, valid = _rotate(b, ang)
        for dy in range(-20, 21, 2):
            for dx in range(-20, 21, 2):
                x0, y0 = max(0, dx), max(0, dy)
                x1, y1 = min(W, W + dx), min(H, H + dy)
                aa = a[y0:y1, x0:x1]
                bb = br[y0 - dy:y1 - dy, x0 - dx:x1 - dx]
                m = valid[y0 - dy:y1 - dy, x0 - dx:x1 - dx]
                aa, bb = aa[m], bb[m]
                if aa.size < 1200:
                    continue
                v = _ncc(aa, bb)
                if v > best[0]:
                    best = (v, dx, dy, ang)
    # refine around the coarse peak
    v0, dx0, dy0, ang0 = best
    for ang in np.arange(ang0 - 2.5, ang0 + 2.6, 1.0):
        br, valid = _rotate(b, ang)
        for dy in range(dy0 - 2, dy0 + 3):
            for dx in range(dx0 - 2, dx0 + 3):
                x0, y0 = max(0, dx), max(0, dy)
                x1, y1 = min(W, W + dx), min(H, H + dy)
                aa = a[y0:y1, x0:x1]
                bb = br[y0 - dy:y1 - dy, x0 - dx:x1 - dx]
                m = valid[y0 - dy:y1 - dy, x0 - dx:x1 - dx]
                aa, bb = aa[m], bb[m]
                if aa.size < 1200:
                    continue
                v = _ncc(aa, bb)
                if v > v0:
                    v0, dx0, dy0, ang0 = v, dx, dy, ang
    return v0, dx0, dy0, ang0


def adb(*args, check=True, **kw):
    return subprocess.run(["adb", *args], check=check, **kw)


def capture(out_path):
    """Run the HAL dump client, wait for the frame and pull it."""
    print("Убери палец с сенсора.")
    input("Нажми Enter, затем приложи палец и держи ~2 секунды... ")
    inner = f"{CHROOT}/tmp/hal1.raw"
    adb("shell", f"rm -f {inner} {CHROOT}/tmp/ac.log; "
                 f"mkdir -p {CHROOT}/tmp/fpdata")
    cmd = (f"nohup chroot {CHROOT} /system/bin/linker64 /authcall "
           f"authdump 45 /tmp/fpdata > /tmp/ac.log 2>&1 &")
    adb("shell", cmd)
    deadline = time.time() + 40
    while time.time() < deadline:
        r = subprocess.run(["adb", "shell", f"test -s {inner} && echo yes"],
                           capture_output=True, text=True)
        if "yes" in r.stdout:
            break
        time.sleep(0.5)
    else:
        adb("shell", "killall -q linker64", check=False)
        raise SystemExit("capture timed out (no live frame)")
    adb("pull", inner, out_path, stdout=subprocess.DEVNULL)
    adb("shell", "killall -q linker64", check=False)
    print(f"captured {out_path}")


def cmd_compare(argv):
    if len(argv) != 2:
        raise SystemExit("usage: fp-match.py compare a.raw b.raw")
    c, dx, dy, ang = best_match(load(argv[0]), load(argv[1]))
    print(f"NCC={c:.3f} shift=({dx},{dy}) rot={ang:.0f}")


def cmd_enroll(argv):
    if not argv:
        raise SystemExit("usage: fp-match.py enroll <name>")
    name = argv[0]
    os.makedirs(STORE, mode=0o700, exist_ok=True)
    path = os.path.join(STORE, name + ".raw")
    capture(path)
    print(f"enrolled {name}")


def cmd_verify(argv):
    if not argv:
        raise SystemExit("usage: fp-match.py verify <name>")
    name = argv[0]
    ref = os.path.join(STORE, name + ".raw")
    if not os.path.exists(ref):
        raise SystemExit(f"no reference {ref}")
    threshold = DEFAULT_THRESHOLD
    if "--threshold" in argv:
        threshold = float(argv[argv.index("--threshold") + 1])
    probe = "/tmp/fp-probe.raw"
    capture(probe)
    c, dx, dy, ang = best_match(load(ref), load(probe))
    print(f"NCC={c:.3f} shift=({dx},{dy}) rot={ang:.0f} threshold={threshold:.2f}")
    print("MATCH" if c >= threshold else "NO MATCH")
    return 0 if c >= threshold else 1


def main():
    if len(sys.argv) < 2:
        print(__doc__)
        return 2
    cmd = sys.argv[1]
    argv = sys.argv[2:]
    if cmd == "compare":
        return cmd_compare(argv)
    if cmd == "enroll":
        return cmd_enroll(argv)
    if cmd == "verify":
        return cmd_verify(argv)
    print(__doc__)
    return 2


if __name__ == "__main__":
    sys.exit(main() or 0)
