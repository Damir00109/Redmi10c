#!/usr/bin/env python3
"""Userspace fingerprint matcher for the Silead sensor on Redmi 10C.

The TA (sileadta) can capture 64x64 8-bit frames; this tool matches them
on the AP without the TA template database (which is unavailable in the
mainline TEE session).

Commands
--------
    fp-match.py compare a.raw b.raw
        Print the best normalised cross-correlation (NCC) over small
        shifts.  Useful for calibrating the threshold offline.

    fp-match.py enroll <name> [--threshold T]
        Capture one frame (through tools/hal-port/sileadrun in the
        chroot) and store it as a reference under
        ~/.local/share/silead-fp/<name>.raw.

    fp-match.py verify <name> [--threshold T]
        Capture one frame and report MATCH / NO MATCH against the stored
        reference.

The capture helper must already be deployed in /tmp/bionicroot (see
tools/hal-port/README.md).  The sensor frame is taken from row 1 (row 0
is a constant 0xff marker row) and the matcher searches +/-8 pixels.

Known limitation (2026-12-06): the current capture path (0x52 with a3=0
after 0x02) returns the sensor's static test/blank image, so different
fingers still correlate ~0.95.  The matcher is ready; the live-frame
retrieval (HAL BMP dump or the 0x23 CAPTURE_IMG_RAW path) still needs to
be fixed before the threshold is meaningful.
"""
import math
import os
import struct
import subprocess
import sys
import time

FRAME = 64 * 64
SHIFT = 8
DEFAULT_THRESHOLD = 0.55
STORE = os.path.expanduser("~/.local/share/silead-fp")
CHROOT = "/tmp/bionicroot"


def load(path):
    with open(path, "rb") as f:
        d = f.read()
    if len(d) != FRAME:
        raise SystemExit(f"{path}: expected {FRAME} bytes, got {len(d)}")
    return d


def ncc(a, b, dx=0, dy=0):
    ax, bx = [], []
    for y in range(1, 63):
        yy = y + dy
        if yy < 1 or yy >= 64:
            continue
        for x in range(0, 63):
            xx = x + dx
            if xx < 0 or xx >= 64:
                continue
            ax.append(a[y * 64 + x])
            bx.append(b[yy * 64 + xx])
    if not ax:
        return 0.0
    ma = sum(ax) / len(ax)
    mb = sum(bx) / len(bx)
    va = sum((v - ma) ** 2 for v in ax)
    vb = sum((v - mb) ** 2 for v in bx)
    if va == 0 or vb == 0:
        return 0.0
    return sum((ax[i] - ma) * (bx[i] - mb) for i in range(len(ax))) / math.sqrt(va * vb)


def best_ncc(a, b):
    best = (-2.0, 0, 0)
    for dy in range(-SHIFT, SHIFT + 1):
        for dx in range(-SHIFT, SHIFT + 1):
            c = ncc(a, b, dx, dy)
            if c > best[0]:
                best = (c, dx, dy)
    return best


def adb(*args, check=True):
    return subprocess.run(["adb", *args], check=check).stdout


def capture(out_path):
    """Run the helper and pull one frame.  The user must tap when asked."""
    print("Убери палец с сенсора.")
    input("Нажми Enter, затем приложи палец и держи ~4 секунды... ")
    # remove old artefacts, start the helper, then poll for the frame
    cmd = (
        f"rm -f {CHROOT}/tmp/cap.raw {CHROOT}/tmp/cap.log; "
        f"mkdir -p {CHROOT}/tmp; chmod 1777 {CHROOT}/tmp; "
        f"nohup chroot {CHROOT} /system/bin/linker64 /sileadrun "
        f"/tmp/cap.raw /tmp/cap.log once >/dev/null 2>&1 &"
    )
    subprocess.run(["adb", "shell", cmd], check=True)
    deadline = time.time() + 40
    while time.time() < deadline:
        r = subprocess.run(
            ["adb", "shell", f"test -s {CHROOT}/tmp/cap.raw && echo yes"],
            capture_output=True, text=True,
        )
        if "yes" in r.stdout:
            break
        time.sleep(0.5)
    else:
        raise SystemExit("capture timed out (no frame)")
    subprocess.run(["adb", "pull", f"{CHROOT}/tmp/cap.raw", out_path],
                   check=True, stdout=subprocess.DEVNULL)
    print(f"captured {out_path}")


def cmd_compare(argv):
    if len(argv) != 2:
        raise SystemExit("usage: fp-match.py compare a.raw b.raw")
    a, b = load(argv[0]), load(argv[1])
    c, dx, dy = best_ncc(a, b)
    print(f"NCC={c:.3f} shift=({dx},{dy})")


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
    c, dx, dy = best_ncc(load(ref), load(probe))
    print(f"NCC={c:.3f} shift=({dx},{dy}) threshold={threshold:.2f}")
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
