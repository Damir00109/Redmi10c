#!/usr/bin/env python3
"""Repeated capture-and-match loop for the Silead sensor.

Every iteration opens one auth/capture window through the HAL dump
client, waits for a tap, matches the frame against a stored reference
and prints MATCH / NO MATCH plus running statistics.

    tools/hal-port/fp-loop.py                     # loop until Ctrl-C
    tools/hal-port/fp-loop.py --count 10
    tools/hal-port/fp-loop.py --ref ~/.local/share/silead-fp/right.raw

Requires the bionic chroot in /tmp/bionicroot (see README).  The user
taps once per iteration; iterations that see no frame are reported as
"no frame" and do not count towards the score.
"""
import argparse
import os
import subprocess
import sys
import time
from importlib.machinery import SourceFileLoader

HERE = os.path.dirname(os.path.abspath(__file__))
fpm = SourceFileLoader("fp_match", os.path.join(HERE, "fp-match.py")).load_module()

PROBE = "/tmp/fp-loop-probe.raw"


def capture_once(timeout):
    """Open one auth window and return local frame path(s), or None.

    The HAL reports several quality stages (1023/1024/1028); each one
    dumps its own halN.raw.  Return all of them and let the caller pick
    the best match (a later stage is usually the final frame).
    """
    inner = f"{fpm.CHROOT}/tmp/hal1.raw"
    fpm.adb("shell", f"killall -q linker64 2>/dev/null; "
                     f"rm -f {fpm.CHROOT}/tmp/hal*.raw {fpm.CHROOT}/tmp/ac.log; "
                     f"mkdir -p {fpm.CHROOT}/tmp/fpdata",
            check=False)
    cmd = (f"nohup chroot {fpm.CHROOT} /system/bin/linker64 /authcall "
           f"authdump {timeout + 10} /tmp/fpdata > /tmp/ac.log 2>&1 &")
    fpm.adb("shell", cmd, check=False)
    deadline = time.time() + timeout
    while time.time() < deadline:
        r = subprocess.run(["adb", "shell", f"test -s {inner} && echo yes"],
                           capture_output=True, text=True)
        if "yes" in r.stdout:
            break
        time.sleep(0.4)
    else:
        fpm.adb("shell", "killall -q linker64", check=False)
        return None
    # give the later quality stages a moment to dump their frames
    time.sleep(1.0)
    r = subprocess.run(["adb", "shell",
                        f"ls {fpm.CHROOT}/tmp/hal*.raw 2>/dev/null"],
                       capture_output=True, text=True)
    names = [n for n in r.stdout.split() if n.endswith(".raw")]
    fpm.adb("shell", "killall -q linker64", check=False)
    local = []
    for idx, n in enumerate(sorted(names)):
        dst = f"{PROBE}.{idx}"
        fpm.adb("pull", n, dst, stdout=subprocess.DEVNULL, check=False)
        if os.path.exists(dst) and os.path.getsize(dst) == 64 * 64:
            local.append(dst)
    return local or None


def main():
    ap = argparse.ArgumentParser()
    default_ref = os.path.join(fpm.STORE, "right.npz")
    if not os.path.exists(default_ref):
        default_ref = os.path.join(fpm.STORE, "right.raw")
    ap.add_argument("--ref", default=default_ref)
    ap.add_argument("--threshold", type=float, default=fpm.DEFAULT_THRESHOLD)
    ap.add_argument("--count", type=int, default=0, help="0 = until Ctrl-C")
    ap.add_argument("--timeout", type=float, default=30.0,
                    help="seconds to wait for one tap")
    a = ap.parse_args()

    if not os.path.exists(a.ref):
        raise SystemExit(f"no reference {a.ref}; run fp-match.py enroll first")
    refs = fpm.load_refs(a.ref)
    print(f"ref={a.ref} threshold={a.threshold:.2f} timeout={a.timeout:.0f}s")
    print("Прикладывай палец по одному разу; Ctrl-C — стоп.\n")

    total = match = frames = 0
    i = 0
    try:
        while a.count == 0 or i < a.count:
            i += 1
            print(f"[{i}] жду касание...", flush=True)
            p = capture_once(a.timeout)
            if not p:
                print(f"[{i}] кадра нет (таймаут), пропуск\n", flush=True)
                continue
            frames += 1
            best = -2.0
            used = 0
            for one in p:
                try:
                    img = fpm.load(one)
                except Exception as e:  # noqa: BLE001 - keep the loop alive
                    print(f"[{i}] ошибка чтения кадра: {e}", flush=True)
                    continue
                v = fpm.score(img, refs)[0]
                used += 1
                if v > best:
                    best = v
            if not used:
                print(f"[{i}] не удалось прочитать кадры, пропуск\n",
                      flush=True)
                continue
            total += 1
            c = best
            ok = c >= a.threshold
            match += ok
            print(f"[{i}] score={c:.3f} "
                  f"-> {'MATCH' if ok else 'NO MATCH'}  "
                  f"({match}/{total} = {100.0 * match / total:.0f}%, "
                  f"кадров {used})\n", flush=True)
    except KeyboardInterrupt:
        pass
    print(f"итог: {match}/{total} MATCH "
          f"({100.0 * match / total:.0f}%), кадров получено {frames}")


if __name__ == "__main__":
    sys.exit(main() or 0)
