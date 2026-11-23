#!/bin/sh
# Earpiece (handset/разговорный динамик) playback test — Redmi 10C mainline.
#
# Vendor mixer path: recon/prev-audio/mixer_paths.xml "handset" +
# "deep-buffer-playback handset" (RX_CDC_DMA_RX_0 Audio Mixer MultiMedia1).
#
# Path: MultiMedia1 -> RX_CODEC_DMA_RX_0 -> RX macro AIF1_PB -> RX0 ->
# INT0 (CLSH_DSM_OUT) -> HPHL_OUT -> SWR -> codec RX1/IN1_HPHL ->
# RDAC3_MUX(RX1) -> RDAC3 -> EAR_RDAC -> EAR PGA -> EAR.
# Shares the codec HPH_L channel with headphone-left (like vendor).
#
# Requires kernel with wcd-earpiece-dai-link (RX_CODEC_DMA_RX_0).
# The AW87xxx loudspeaker PA must stay OFF — earpiece is codec-internal.
#
# Usage: earpiece-play.sh <wav> [len-sec]
#   VOL     = RX_RX0 Digital/Mix volume (84 = vendor 0 dB; default 70 = -14 dB)
#   EAR_VOL = EAR_PA Volume raw 0..16 (0 = +6 dB vendor G_6_DB; default 0)

set -e
WAV="$1"
LEN="${2:-5}"
VOL="${VOL:-70}"
EAR_VOL="${EAR_VOL:-0}"
CARD=XiaomiRedmi10C
PA=/sys/bus/i2c/drivers/aw87xxx-mini/2-0058/mode
C="amixer -c $CARD cset"

# Loudspeaker PA off — earpiece does not use it
echo off > "$PA" 2>/dev/null || true

# --- Safe baseline: kill speaker/AUX/HP paths ---
$C name="RX_CODEC_DMA_RX_1 Audio Mixer MultiMedia1" 0 >/dev/null
$C name="RX_MACRO RX2 MUX" ZERO >/dev/null
$C name="RX INT2_1 MIX1 INP0" ZERO >/dev/null
$C name="RX INT2_1 MIX1 INP1" ZERO >/dev/null
$C name="RX INT2_1 MIX1 INP2" ZERO >/dev/null
$C name="RX INT2_1 INTERP" ZERO >/dev/null
$C name="AUX_RDAC Switch" off >/dev/null
$C name="LO Switch" off >/dev/null
$C name="HPHL Switch" off >/dev/null
$C name="HPHR Switch" off >/dev/null
$C name="HPHL_RDAC Switch" off >/dev/null
$C name="HPHR_RDAC Switch" off >/dev/null
$C name="RX_MACRO RX0 MUX" ZERO >/dev/null
$C name="RX INT0_1 MIX1 INP0" ZERO >/dev/null
$C name="RX INT0_1 MIX1 INP1" ZERO >/dev/null
$C name="RX INT0_1 MIX1 INP2" ZERO >/dev/null
$C name="RX INT0 DEM MUX" NORMAL_DSM_OUT >/dev/null
$C name="RX_EAR Mode Switch" off >/dev/null
$C name="EAR_RDAC Switch" off >/dev/null
$C name="RX_RX0 Digital Volume" 0 >/dev/null
$C name="RX_RX0 Mix Digital Volume" 0 >/dev/null
$C name="HPHL_COMP Switch" off >/dev/null
$C name="HPHR_COMP Switch" off >/dev/null

# --- Enable earpiece route (vendor "handset" path) ---
# NOTE: HPHL Switch must be set BEFORE the stream starts — it builds the
# codec SWR port_config consumed by sdw_stream_add_slave() at hw_params.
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

# Digital mute -> start stream -> unmute -> mute before close -> delayed
# teardown (same click-free discipline as speaker-play.sh)
aplay -D hw:$CARD -c1 -r48000 "$WAV" &
AP=$!
sleep 1
$C name="RX_RX0 Digital Volume" "$VOL" >/dev/null
$C name="RX_RX0 Mix Digital Volume" "$VOL" >/dev/null

# Click-free shutdown: mute -> power down the codec analog switches while
# the stream is STILL OPEN (graceful PRE/POST_PMD sequence with class-H
# discharge) -> only then let the stream close. Letting DAPM power the
# analog stage down at stream close produces an audible pop.
ELAPSED=1
WAIT=$(awk -v l="$LEN" -v e="$ELAPSED" 'BEGIN{d=l-3.4-e; if(d<0)d=0; printf "%.2f", d}')
sleep "$WAIT"
$C name="RX_RX0 Digital Volume" 0 >/dev/null
$C name="RX_RX0 Mix Digital Volume" 0 >/dev/null
# rapid full teardown right after mute (user-verified click-free):
# EAR_RDAC kills codec analog, HPHL Switch + rx-macro route reset drop the
# remaining widgets while the stream is still open and muted
$C name="EAR_RDAC Switch" off >/dev/null
sleep 0.1
$C name="HPHL Switch" off >/dev/null
sleep 0.1
$C name="RX_MACRO RX0 MUX" ZERO >/dev/null
$C name="RX INT0_1 MIX1 INP0" ZERO >/dev/null
$C name="RX INT0 DEM MUX" NORMAL_DSM_OUT >/dev/null
sleep 0.4
wait $AP || true

# --- Teardown: leave nothing powered ---
$C name="RX_CODEC_DMA_RX_0 Audio Mixer MultiMedia1" 0 >/dev/null
$C name="RX_MACRO RX0 MUX" ZERO >/dev/null
$C name="RX INT0_1 MIX1 INP0" ZERO >/dev/null
$C name="RX INT0 DEM MUX" NORMAL_DSM_OUT >/dev/null
