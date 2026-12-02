#!/usr/bin/env python3
# pdc-coverage.py — compare the modem's PDC store against the staged MCFG tree.
#
# The modem's PDC store is what governs the carrier configuration it can pick
# without any Android-side provisioning.  The big `mcfg_sw` tree in
# /lib/firmware only helps if something loads a config from it (PDC load or
# MCFG).  This tool answers "which staged configs are already in the store?".
#
# Usage:
#   qmicli -d qrtr://0 --pdc-list-configs=software > pdc.txt
#   tools/pdc-coverage.py --list pdc.txt [--tree DIR] [--markdown]
#
# Matching is done by file size first, then by SHA1, so a stale size-only match
# is reported separately from an exact content match.
import argparse
import hashlib
import os
import re
import sys

DEFAULT_TREE = "initramfs/lib/firmware/qcom/sm6225/modem_pr/mcfg/configs/mcfg_sw"


def parse_list(path):
    """Parse `qmicli --pdc-list-configs` output into a list of dicts."""
    entries = []
    cur = None
    with open(path, encoding="utf-8", errors="replace") as fh:
        for line in fh:
            line = line.strip()
            m = re.match(r"^Configuration (\d+):$", line)
            if m:
                if cur:
                    entries.append(cur)
                cur = {"n": int(m.group(1))}
                continue
            if cur is None:
                continue
            for key, label in (("desc", "Description:"),
                               ("type", "Type:"),
                               ("status", "Status:"),
                               ("size", "Size:"),
                               ("id", "ID:")):
                if line.startswith(label):
                    cur[key] = line.split(":", 1)[1].strip()
    if cur:
        entries.append(cur)
    for e in entries:
        e["size"] = int(e.get("size", "0"))
        e["sha1"] = (e.get("id") or "").replace(":", "").lower()
    return entries


def scan_tree(root):
    files = []
    for dirpath, _dirs, names in os.walk(root):
        for name in names:
            if name != "mcfg_sw.mbn":
                continue
            p = os.path.join(dirpath, name)
            try:
                data = open(p, "rb").read()
            except OSError:
                continue
            rel = os.path.relpath(os.path.dirname(p), root)
            files.append({
                "path": p,
                "rel": rel,
                "size": len(data),
                "sha1": hashlib.sha1(data).hexdigest(),
            })
    return files


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--list", required=True, help="qmicli --pdc-list-configs output")
    ap.add_argument("--tree", default=DEFAULT_TREE)
    ap.add_argument("--markdown", action="store_true")
    args = ap.parse_args()

    entries = parse_list(args.list)
    if not entries:
        sys.exit("no PDC configurations parsed from %s" % args.list)
    tree = scan_tree(args.tree)
    if not tree:
        sys.exit("no mcfg_sw.mbn files under %s" % args.tree)

    by_sha1 = {f["sha1"]: f for f in tree}
    by_size = {}
    for f in tree:
        by_size.setdefault(f["size"], []).append(f)

    used = set()
    rows = []
    for e in entries:
        hit = by_sha1.get(e["sha1"])
        exact = hit is not None
        if hit is None:
            cand = by_size.get(e["size"], [])
            hit = cand[0] if len(cand) == 1 else None
        if hit:
            used.add(hit["path"])
        rows.append((e, hit, exact))

    covered = sum(1 for _e, h, _x in rows if h)
    exact = sum(1 for _e, _h, x in rows if x)
    print("PDC store: %d configs, %d matched to the staged tree (%d exact SHA1)"
          % (len(entries), covered, exact))
    print("Staged tree: %d mcfg_sw.mbn files, %d in store, %d staged-only"
          % (len(tree), len(used), len(tree) - len(used)))

    if args.markdown:
        print("\n| # | Status | Size | Description | Store ID | Tree path | Match |")
        print("|---|---|---|---|---|---|---|")
        for e, hit, exact in rows:
            print("| %d | %s | %d | %s | `%s` | `%s` | %s |"
                  % (e["n"], e.get("status", "?"), e["size"], e.get("desc", "?"),
                     e["sha1"], hit["rel"] if hit else "—",
                     "SHA1" if exact else ("size" if hit else "**missing**")))
    else:
        for e, hit, exact in rows:
            print("  %-8s %-40s %s"
                  % (e.get("status", "?"), e.get("desc", "?"),
                     (hit["rel"] if hit else "not in staged tree")
                     + (" (sha1)" if exact else "")))

    # Region summary for the staged-only files.
    regions = {}
    for f in tree:
        if f["path"] in used:
            continue
        parts = f["rel"].split(os.sep)
        region = parts[1] if len(parts) > 2 else "?"
        regions[region] = regions.get(region, 0) + 1
    if regions:
        print("\nStaged-only by region: " +
              ", ".join("%s=%d" % kv for kv in sorted(regions.items())))


if __name__ == "__main__":
    main()
