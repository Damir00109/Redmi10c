#!/bin/sh
# Safe speaker playback for Redmi 10C mainline — click-free sequence.
#
# Requires: Ubuntu rootfs, kernel with wcd-playback-dai-link,
# card "XiaomiRedmi10C", aw87xxx-mini at 2-0058,
# fs1599-mini boost at 2-0034 (optional, skipped if absent).
# The vendor speaker route is configured below on every run: DAPM tears
# the mixer route down when the PCM closes, so re-applying it is required
# for repeat playback.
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
KERNEL_PA="${KERNEL_PA:-1}"

# KERNEL_PA=1: the AW87xxx on/off timing is handled by the kernel
# (lpass-rx-macro mute_stream).  Keep the script's PA writes only for
# comparison with the old userspace sequence.
pa_set() {
	[ "$KERNEL_PA" = "1" ] && return 0
	echo "$1" > "$PA" 2>/dev/null || true
}
C="amixer -c $CARD cset"

# Vendor speaker route (mixer_paths.xml "speaker"): RX1 -> RX2 -> AUX.
# Deliberately no LO Switch / RX HPH Mode: the vendor path does not set
# them, and enabling them in mainline adds audible noise.
$C name="RX_CODEC_DMA_RX_0 Audio Mixer MultiMedia1" 0 >/dev/null
$C name="RX_MACRO RX0 MUX" ZERO >/dev/null
$C name="RX INT0_1 MIX1 INP0" ZERO >/dev/null
$C name="RX INT0 DEM MUX" NORMAL_DSM_OUT >/dev/null
$C name="RX_EAR Mode Switch" off >/dev/null
$C name="EAR_RDAC Switch" off >/dev/null
$C name="HPHL Switch" off >/dev/null
$C name="RX_CODEC_DMA_RX_1 Audio Mixer MultiMedia1" 1 >/dev/null
$C name="RX_MACRO RX2 MUX" AIF2_PB >/dev/null
$C name="RX INT2_1 MIX1 INP0" RX2 >/dev/null
$C name="RX INT2_1 MIX1 INP1" ZERO >/dev/null
$C name="RX INT2_1 MIX1 INP2" ZERO >/dev/null
$C name="RX INT2_1 INTERP" "RX INT2_1 MIX1" >/dev/null
$C name="AUX_HPF Switch" on >/dev/null
$C name="AUX PATH Mode" HP_MODE >/dev/null
$C name="AUX_RDAC Switch" on >/dev/null
$C name="LO Switch" on >/dev/null
# Enum labels are scrambled: this string selects real CLS_H_ULP (item 5).
$C name="RX HPH Mode" "CLS_H_LOHIFI" >/dev/null
$C name="RX_COMP1 Switch" off >/dev/null
$C name="RX_COMP2 Switch" off >/dev/null
$C name="HPHL_COMP Switch" off >/dev/null
$C name="HPHR_COMP Switch" off >/dev/null

$C name="RX_RX2 Digital Volume" 0 >/dev/null
$C name="RX_RX2 Mix Digital Volume" 0 >/dev/null
pa_set off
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
pa_set music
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
pa_set off
[ -w "$BOOST" ] && echo off > "$BOOST" || true
wait $AP
