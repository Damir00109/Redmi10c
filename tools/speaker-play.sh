#!/bin/sh
# Safe speaker playback for Redmi 10C mainline — click-free sequence.
#
# Requires: Ubuntu rootfs, kernel with wcd-playback-dai-link,
# card "XiaomiRedmi10C", aw87xxx-mini at 2-0058,
# fs1599-mini boost at 2-0034 (optional, skipped if absent).
# Route must be pre-configured (recon/safe-speaker-*/README.md).
#
# Usage: speaker-play.sh <wav> [audio-length-sec]
#
# A/B-tested rule: PA 'off' must land >= ~0.5 s BEFORE the PCM stream
# closes, else codec AUX power-down clicks into the live PA.
# All sleeps below are relative to aplay start.

set -e
WAV="$1"
LEN="${2:-5}"
VOL="${VOL:-70}"           # RX_RX2 Digital Volume (84=0dB, 70=-14dB, 124=+40dB)
CARD=XiaomiRedmi10C
PA=/sys/bus/i2c/drivers/aw87xxx-mini/2-0058/mode
BOOST=/sys/bus/i2c/drivers/fs1599-mini/2-0034/power
C="amixer -c $CARD cset"

$C name="RX_RX2 Digital Volume" 0 >/dev/null
$C name="RX_RX2 Mix Digital Volume" 0 >/dev/null
echo off > "$PA"
[ -w "$BOOST" ] && echo off > "$BOOST" || true

# t=0   aplay starts; codec AUX powers up with muted (vol=0) input
# t=1.0 FS1599 boost on (PVDD for PA), then PA 'music' while input silent
# t=1.5 digital unmute -> tone
# t=LEN-0.9 digital mute again
# t=LEN-0.5 PA 'off', then boost off (>=0.5 s before stream close ~LEN)
aplay -D hw:$CARD -c2 -r48000 "$WAV" &
AP=$!
sleep 1
[ -w "$BOOST" ] && echo on > "$BOOST" || true
sleep 0.1
echo music > "$PA"
sleep 0.5
$C name="RX_RX2 Digital Volume" "$VOL" >/dev/null
$C name="RX_RX2 Mix Digital Volume" "$VOL" >/dev/null

# sleep until LEN-0.9 from aplay start (elapsed so far ~1.5)
ELAPSED=1.5
WAIT=$(awk -v l="$LEN" -v e="$ELAPSED" 'BEGIN{d=l-0.9-e; if(d<0)d=0; printf "%.2f", d}')
sleep "$WAIT"
$C name="RX_RX2 Digital Volume" 0 >/dev/null
$C name="RX_RX2 Mix Digital Volume" 0 >/dev/null

# currently at LEN-0.9, need PA off at LEN-0.5 -> +0.4
sleep 0.4
echo off > "$PA"
[ -w "$BOOST" ] && echo off > "$BOOST" || true
wait $AP
