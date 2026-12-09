#!/usr/bin/env bash
# check-style.sh [--file PATH] — прогон checkpatch по нашему коду.
#
#   tools/check-style.sh                сводка по kernel.patch
#   tools/check-style.sh --file FILE    один файл в режиме -f (strict)
#
# Требует собранное дерево out/src/linux (scripts/checkpatch.pl).
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
KSRC="$ROOT/out/src/linux"
CP="$KSRC/scripts/checkpatch.pl"

[ -f "$CP" ] || { echo "нет $CP — сначала ./build.sh" >&2; exit 1; }

if [ "${1:-}" = "--file" ]; then
	[ -n "${2:-}" ] || { echo "usage: $0 --file PATH" >&2; exit 1; }
	exec perl "$CP" --no-tree --strict -f "$2"
fi

perl "$CP" --no-tree --strict --ignore FILE_PATH_CHANGES - < "$ROOT/kernel.patch"
