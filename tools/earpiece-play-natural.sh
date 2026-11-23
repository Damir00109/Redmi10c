#!/bin/sh
# Earpiece playback — T1 "natural close" variant.
# Hypothesis: vendor never touches codec analog switches manually; codec PMD
# happens only via stream stop where rx-macro PGA_MUTE is already applied
# by snd_soc_dai_digital_mute(). Manual switch-offs cause the residual pop.
# This variant: route on -> play -> volume mute tail -> close -> minimal
# digital-only teardown. NO codec analog switch toggling at all.
#
# Usage: earpiece-play-natural.sh <wav> [len-sec]

set -e
WAV="$1"
LEN="${2:-5}"
VOL="${VOL:-70}"
EAR_VOL="${EAR_VOL:-0}"
CARD=XiaomiRedmi10C
C="amixer -c $CARD cset"

# --- Safe baseline ---
$C name="RX_CODEC_DMA_RX_1 Audio Mixer MultiMedia1" 0 >/dev/null
$C name="RX_MACRO RX2 MUX" ZERO >/dev/null
$C name="RX INT2_1 MIX1 INP0" ZERO >/dev/null
$C name="RX INT2_1 INTERP" ZERO >/dev/null
$C name="AUX_RDAC Switch" off >/dev/null
$C name="LO Switch" off >/dev/null
$C name="RX_MACRO RX0 MUX" ZERO >/dev/null
$C name="RX INT0_1 MIX1 INP0" ZERO >/dev/null
$C name="RX INT0 DEM MUX" NORMAL_DSM_OUT >/dev/null
$C name="RX_RX0 Digital Volume" 0 >/dev/null
$C name="RX_RX0 Mix Digital Volume" 0 >/dev/null
$C name="HPHL_COMP Switch" off >/dev/null
$C name="HPHR_COMP Switch" off >/dev/null

# --- Enable earpiece route (all before stream start) ---
$C name="RX_CODEC_DMA_RX_0 Audio Mixer MultiMedia1" 1 >/dev/null
$C name="RX_MACRO RX0 MUX" AIF1_PB >/dev/null
$C name="RX INT0_1 MIX1 INP0" RX0 >/dev/null
$C name="RX INT0_1 INTERP" "RX INT0_1 MIX1" >/dev/null
$C name="RX INT0 DEM MUX" CLSH_DSM_OUT >/dev/null
$C name="RX_EAR Mode Switch" on >/dev/null
$C name="RX HPH Mode" "CLS_H_LOHIFI" >/dev/null
$C name="RX_RX0 Digital Volume" 0 >/dev/null
$C name="RX_RX0 Mix Digital Volume" 0 >/dev/null
$C name="HPHL Switch" on >/dev/null
$C name="EAR_RDAC Switch" on >/dev/null
$C name="RDAC3_MUX" RX1 >/dev/null
$C name="EAR_PA Volume" "$EAR_VOL" >/dev/null

# play muted -> unmute -> mute ~1.5 s before end -> close naturally
aplay -D hw:$CARD -c1 -r48000 "$WAV" &
AP=$!
sleep 1
$C name="RX_RX0 Digital Volume" "$VOL" >/dev/null
$C name="RX_RX0 Mix Digital Volume" "$VOL" >/dev/null

ELAPSED=1
WAIT=$(awk -v l="$LEN" -v e="$ELAPSED" 'BEGIN{d=l-1.5-e; if(d<0)d=0; printf "%.2f", d}')
sleep "$WAIT"
$C name="RX_RX0 Digital Volume" 0 >/dev/null
$C name="RX_RX0 Mix Digital Volume" 0 >/dev/null
wait $AP

# --- Teardown: digital route only; codec analog was already powered down
# by DAPM at stream close (digital_mute -> PGA_MUTE -> widget PMD) ---
$C name="RX_CODEC_DMA_RX_0 Audio Mixer MultiMedia1" 0 >/dev/null
$C name="RX_MACRO RX0 MUX" ZERO >/dev/null
$C name="RX INT0_1 MIX1 INP0" ZERO >/dev/null
$C name="RX INT0 DEM MUX" NORMAL_DSM_OUT >/dev/null
