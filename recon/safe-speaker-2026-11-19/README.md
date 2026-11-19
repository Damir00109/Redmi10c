# Safe speaker state — 2026-11-19 (best known working config)

First clean+audible speaker playback on mainline 7.3.0-dirty.
Tone: 1 kHz sine, 20% amplitude, stereo 48 kHz — sound good, clicks ELIMINATED
via digital-mute wrap (see below). Residual low-level noise at stream start
may remain (PA bias settle); acceptable for now.

## Click-free playback (FINAL, verified)

Use `tools/speaker-play.sh <wav> [len]` — implements this sequence:

- t=0:    `RX_RX2 Digital Volume = 0` + `RX_RX2 Mix Digital Volume = 0`,
          PA `off`, then `aplay` starts (codec AUX powers up on silence)
- t=1.0:  PA `music` (PA on while codec input still muted)
- t=1.5:  digital volume -> 70 (-14 dB)
- t=LEN-0.9: digital volume -> 0
- t=LEN-0.5: PA `off`  **must be >= ~0.5 s before stream close** —
          otherwise codec AUX power-down clicks into the live PA
          (this was the remaining end-click cause, A/B verified)
- stream closes -> codec powers down silently

Root cause of original clicks: mainline lacks vendor's RX3-mute event
(`WCD_BOLERO_EVT_RX_MUTE` in wcd937x AUX PA handler) — digital mute via
`RX_RX2 Digital Volume` achieves the same effect from userspace.

## Recipe (run on device, card `XiaomiRedmi10C`)

Reset (safe baseline — kills ALL outputs):

```sh
C="amixer -c XiaomiRedmi10C cset"
$C name="RX_MACRO RX2 MUX" ZERO
$C name="RX INT2_1 MIX1 INP0" ZERO
$C name="RX INT2_1 MIX1 INP1" ZERO
$C name="RX INT2_1 MIX1 INP2" ZERO
$C name="RX INT2_1 INTERP" ZERO
$C name="AUX PATH Mode" NORMAL_MODE
$C name="AUX_RDAC Switch" off
$C name="LO Switch" off
$C name="HPHL Switch" off
$C name="HPHR Switch" off
$C name="HPHL_RDAC Switch" off
$C name="HPHR_RDAC Switch" off
$C name="EAR_RDAC Switch" off
$C name="RX_COMP1 Switch" off
$C name="RX_COMP2 Switch" off
$C name="CLSH PA Switch" off
$C name="DSD_L Switch" off
$C name="DSD_R Switch" off
$C name="RX_RX2 Digital Volume" 70    # -14 dB (~20%)
$C name="RX_RX2 Mix Digital Volume" 70
echo off > /sys/bus/i2c/drivers/aw87xxx-mini/2-0058/mode
```

Enable route:

```sh
$C name="RX_MACRO RX2 MUX" AIF2_PB
$C name="RX INT2_1 MIX1 INP0" RX2
$C name="RX INT2_1 INTERP" "RX INT2_1 MIX1"
$C name="RX HPH Mode" "CLS_H_LOHIFI"   # item5 -> real CLS_H_ULP (enum labels scrambled!)
$C name="AUX_HPF Switch" on
$C name="AUX PATH Mode" HP_MODE
$C name="AUX_RDAC Switch" on
$C name="LO Switch" on
```

Play with PA sequencing (kills clicks):

```sh
echo off > /sys/bus/i2c/drivers/aw87xxx-mini/2-0058/mode
(aplay -D hw:XiaomiRedmi10C -c2 -r48000 /tmp/tone.wav & AP=$!
 sleep 1
 echo music > /sys/bus/i2c/drivers/aw87xxx-mini/2-0058/mode
 sleep N
 echo off > /sys/bus/i2c/drivers/aw87xxx-mini/2-0058/mode
 wait $AP)
```

## Key facts

- `RX_RX2 Digital Volume` scale: 0..124, 84=0 dB, 124=+40 dB, 70=-14 dB.
- `RX HPH Mode` enum items are SCRAMBLED vs real class-H modes (see
  docs/AUDIO-RECON.md §9.3.A): item5 'CLS_H_LOHIFI' => real CLS_H_ULP,
  item3 'CLS_H_LP' => real CLS_AB.
- Android reference (mixer_paths.xml): RX2/AUX route, RX_RX2 vol ~79-84,
  AUX PATH HP_MODE, aw87xxx Music, mono channel.
- dmesg after run: clean; DAPM powers down fully after stream end.
- amixer-contents.txt = full control dump in this state.
