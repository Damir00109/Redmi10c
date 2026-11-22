#!/usr/bin/env bash
# Microphone capture for Redmi 10C (SM6225) — mainline audio bring-up.
#
# The WCD937x TX path needs several enum/bool kcontrols that DAPM does NOT
# set automatically (they default to ZERO/MSM_DMIC). Without them the PCM
# stream runs but delivers no data (arecord -> EIO / 44-byte WAV).
#
# IMPORTANT: do NOT use arecord -D default — on the Ubuntu rootfs 'default'
# resolves through the PulseAudio plugin and records Pulse's silent source,
# bypassing the codec entirely (produces a zero-filled WAV while
# /proc/asound/.../status stays "closed"). Use hw:0,0 directly.
#
# Usage on device (adb shell):
#   CARD=XiaomiRedmi10C bash mic-capture.sh [rate] [seconds] [outfile]
# Defaults: 48000 Hz, 20 s, /data/local/tmp/mic.wav
#
# Mixer values follow vendor mixer_paths.xml "amic1"/"record-mic":
# ADC1 Volume = 8 (~2 dB; vendor relies on ADSP AGC for level — raw path
# is quiet but clean; use 12-14 if more level is needed).

set -euo pipefail
CARD="${CARD:-XiaomiRedmi10C}"
RATE="${1:-48000}"
SECS="${2:-20}"
OUT="${3:-/data/local/tmp/mic.wav}"
VOL="${VOL:-8}"

C="amixer -c $CARD cset"
$C name='TX SMIC MUX0'            SWR_MIC0 >/dev/null  # ADC1 -> SWR input 0
$C name='TX DEC0 MUX'             SWR_MIC  >/dev/null  # DEC0 <- SMIC MUX0
$C name='TX_AIF1_CAP Mixer DEC0'  1       >/dev/null  # DEC0 -> AIF1 ch0
$C name='ADC1 Switch'             1       >/dev/null  # codec ADC1 on
$C name='ADC1_MIXER Switch'       1       >/dev/null
$C name='ADC1 Volume'             "$VOL"  >/dev/null
$C numid=783                      1       >/dev/null  # MultiMedia1 Mixer TX_CODEC_DMA_TX_3

exec arecord -D "hw:0,0" -f S16_LE -r "$RATE" -c 1 -d "$SECS" "$OUT"
