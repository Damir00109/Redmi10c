#!/usr/bin/env python3
"""Userspace fingerprint matcher for the Silead sensor on Redmi 10C.

Live 64x64 frames are obtained through the vendor HAL's debug dump:
`silfp_impl_set_capture_dump_flag(4)` makes the HAL copy the captured
image into globals that tools/hal-port/authcall.c reads from
/proc/self/mem (`authcall authdump` / `authcall twice`).

The matcher works on the raw frames: NCC is invariant to the contrast
stretch the eye likes, and band-passing the 64x64 ridge pattern amplifies
its periodicity, which causes false accepts.  It searches shifts +/-24 px
and rotations +/-20 deg.

Enrollment stores several frames (`enroll name --count 8`) and
verification scores the mean NCC over all stored frames, mirroring how
Android builds a fingerprint map from many touches.  Calibrated
2026-12-09 on live captures: same finger 0.35-0.44, different finger
0.12-0.20.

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
DEFAULT_THRESHOLD = 0.28
STORE = os.path.expanduser("~/.local/share/silead-fp")
CHROOT = "/tmp/bionicroot"

# Frequency-domain band-pass: the sensor's fixed diagonal pattern sits at
# a lower spatial frequency than the fingerprint ridges, so keeping only
# ~0.20-0.45 cycles/px suppresses it and leaves the ridges.
_ky = np.fft.fftfreq(H)[:, None]
_kx = np.fft.fftfreq(W)[None, :]
_R = np.sqrt(_kx ** 2 + _ky ** 2)
_BAND = np.exp(-0.5 * ((_R - 0.325) / 0.06) ** 2)
_yy, _xx = np.mgrid[0:H, 0:W]


def load(path):
    with open(path, "rb") as f:
        d = f.read()
    if len(d) != FRAME:
        raise SystemExit(f"{path}: expected {FRAME} bytes, got {len(d)}")
    return np.frombuffer(d, dtype=np.uint8).reshape(H, W).astype(np.float64)


def load_refs(path):
    """Load a single .raw frame or an .npz map of enrolled frames."""
    if path.endswith(".npz"):
        with np.load(path) as d:
            frames = d["frames"]
        return [frames[i].astype(np.float64) for i in range(len(frames))]
    return [load(path)]


def score(img, refs):
    """Mean/median/max NCC of one probe against all enrolled frames."""
    s = [best_match(img, r)[0] for r in refs]
    return float(np.mean(s)), float(np.median(s)), float(np.max(s)), s


def bandpass(img):
    return np.real(np.fft.ifft2(np.fft.fft2(img) * _BAND))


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
    best = (-2.0, 0, 0, 0)
    min_pix = int(W * H * 0.5)
    for ang in range(-20, 21, 5):
        br, valid = _rotate(b, ang)
        for dy in range(-24, 25, 2):
            for dx in range(-24, 25, 2):
                x0, y0 = max(0, dx), max(0, dy)
                x1, y1 = min(W, W + dx), min(H, H + dy)
                aa = a[y0:y1, x0:x1]
                bb = br[y0 - dy:y1 - dy, x0 - dx:x1 - dx]
                m = valid[y0 - dy:y1 - dy, x0 - dx:x1 - dx]
                aa, bb = aa[m], bb[m]
                if aa.size < min_pix:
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
                if aa.size < min_pix:
                    continue
                v = _ncc(aa, bb)
                if v > v0:
                    v0, dx0, dy0, ang0 = v, dx, dy, ang
    return v0, dx0, dy0, ang0


def adb(*args, check=True, **kw):
    return subprocess.run(["adb", *args], check=check, **kw)


def capture(out_path, timeout=40):
    """Run the HAL dump client, wait for the frame and pull it.

    Returns True on success, False on timeout (caller may retry)."""
    print("Убери палец с сенсора.")
    input("Нажми Enter, затем приложи палец и держи ~2 секунды... ")
    inner = f"{CHROOT}/tmp/hal1.raw"
    adb("shell", f"killall -q linker64 2>/dev/null; "
                 f"rm -f {CHROOT}/tmp/hal*.raw {CHROOT}/tmp/ac.log; "
                 f"mkdir -p {CHROOT}/tmp/fpdata")
    cmd = (f"nohup chroot {CHROOT} /system/bin/linker64 /authcall "
           f"authdump {timeout + 15} /tmp/fpdata > /tmp/ac.log 2>&1 &")
    adb("shell", cmd)

    # Wait until the client has really opened the auth window; a tap
    # before that is lost and the HAL waits for the next finger-down.
    ready = time.time() + 10
    while time.time() < ready:
        r = subprocess.run(["adb", "shell", f"grep -a -c 'auth=0' /tmp/ac.log"],
                           capture_output=True, text=True)
        if r.stdout.strip() not in ("", "0"):
            break
        time.sleep(0.3)
    print(">>> ПРИЛОЖИ ПАЛЕЦ И ДЕРЖИ ~2 СЕКУНДЫ <<<", flush=True)

    deadline = time.time() + timeout
    while time.time() < deadline:
        r = subprocess.run(["adb", "shell", f"test -s {inner} && echo yes"],
                           capture_output=True, text=True)
        if "yes" in r.stdout:
            break
        time.sleep(0.5)
    else:
        adb("shell", "killall -q linker64", check=False)
        print("нет кадра (таймаут)")
        return False
    adb("pull", inner, out_path, stdout=subprocess.DEVNULL)
    adb("shell", "killall -q linker64", check=False)
    print(f"captured {out_path}")
    return True


def cmd_compare(argv):
    if len(argv) != 2:
        raise SystemExit("usage: fp-match.py compare a.raw b.raw")
    c, dx, dy, ang = best_match(load(argv[0]), load(argv[1]))
    print(f"NCC={c:.3f} shift=({dx},{dy}) rot={ang:.0f}")


def cmd_enroll(argv):
    if not argv:
        raise SystemExit("usage: fp-match.py enroll <name> [--count N]")
    name = argv[0]
    count = 8
    if "--count" in argv:
        count = int(argv[argv.index("--count") + 1])
    os.makedirs(STORE, mode=0o700, exist_ok=True)
    tmp = "/tmp/fp-enroll.raw"
    frames = []
    i = 0
    while len(frames) < count and i < count * 2:
        i += 1
        print(f"--- enroll {len(frames) + 1}/{count}")
        if not capture(tmp, timeout=20):
            continue
        frames.append(load(tmp))

    kept = frames
    if len(frames) >= 3:
        n = len(frames)
        mat = np.zeros((n, n))
        for i in range(n):
            for j in range(i + 1, n):
                v = best_match(frames[i], frames[j])[0]
                mat[i, j] = mat[j, i] = v
        means = mat.sum(axis=1) / (n - 1)
        limit = max(0.20, float(means.max()) - 0.20)
        keep = [i for i in range(n) if means[i] >= limit]
        if len(keep) >= 3:
            kept = [frames[i] for i in keep]
        print("   frame means:", " ".join(f"{m:.2f}" for m in means),
              f"-> keep {len(kept)}/{n}")

    arr = np.array([f.astype(np.uint8) for f in kept])
    path = os.path.join(STORE, name + ".npz")
    np.savez(path, frames=arr)
    print(f"enrolled {name}: {len(kept)} frame(s) -> {path}")


def _ref_path(name):
    for ext in (".npz", ".raw"):
        p = os.path.join(STORE, name + ext)
        if os.path.exists(p):
            return p
    raise SystemExit(f"no reference {name} in {STORE}")


def cmd_verify(argv):
    if not argv:
        raise SystemExit("usage: fp-match.py verify <name> [--count N] [--threshold T]")
    name = argv[0]
    count = 3
    if "--count" in argv:
        count = int(argv[argv.index("--count") + 1])
    threshold = DEFAULT_THRESHOLD
    if "--threshold" in argv:
        threshold = float(argv[argv.index("--threshold") + 1])
    refs = load_refs(_ref_path(name))
    probe = "/tmp/fp-probe.raw"
    scores = []
    i = 0
    while len(scores) < count and i < count * 3:
        i += 1
        if not capture(probe, timeout=20):
            continue
        mean, med, mx, _ = score(load(probe), refs)
        scores.append(mean)
        print(f"probe {len(scores)}: mean={mean:.3f} median={med:.3f} max={mx:.3f}")
    final = float(np.median(scores))
    votes = sum(1 for v in scores if v >= threshold)
    ok = final >= threshold and votes >= (len(scores) + 1) // 2
    print(f"map score={final:.3f} votes={votes}/{len(scores)} "
          f"threshold={threshold:.2f}")
    print("MATCH" if ok else "NO MATCH")
    return 0 if ok else 1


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
