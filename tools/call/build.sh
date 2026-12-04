#!/bin/bash
# Build the tinyalsa-based voice helpers for the Redmi 10C call path.
#
#   tools/call/build.sh          build into rootfs overlay usr/local/bin
#   tools/call/build.sh --push   also adb push them to /usr/local/bin
#
# q6voice needs both helpers during a call:
#   voice_pcm     hw:0,4 IN+OUT (starts/stops the vocproc)
#   voice_uplink  hw:0,0 IN, 1 ch (keeps TX_CODEC_DMA_TX_3 running)
set -euo pipefail

ROOT=$(cd "$(dirname "$0")/../.." && pwd)
TINY=${TINYALSA_DIR:-$ROOT/cache/tinyalsa}
OUT=${OUT:-$ROOT/rootfs/tools/rain-overlay/usr/local/bin}
CC=aarch64-linux-gnu-gcc
AR=aarch64-linux-gnu-ar

if [ ! -d "$TINY/.git" ]; then
	git clone --depth 1 https://github.com/tinyalsa/tinyalsa.git "$TINY"
fi

make -C "$TINY/src" CC="$CC" AR="$AR" \
	CFLAGS="-O2 -fPIC" libtinyalsa.a >/dev/null

mkdir -p "$OUT"
for p in voice_pcm voice_uplink; do
	"$CC" -static -O2 -I"$TINY/include" \
		-o "$OUT/$p" "$ROOT/tools/call/$p.c" "$TINY/src/libtinyalsa.a"
	chmod 755 "$OUT/$p"
done

if [ "${1:-}" = "--push" ]; then
	adb push "$OUT/voice_pcm" "$OUT/voice_uplink" /usr/local/bin/
	adb shell 'chmod 755 /usr/local/bin/voice_pcm /usr/local/bin/voice_uplink'
	adb push "$ROOT/rootfs/tools/rain-overlay/usr/local/sbin/raincall" \
		/usr/local/sbin/raincall
	adb shell 'chmod 755 /usr/local/sbin/raincall'
fi
