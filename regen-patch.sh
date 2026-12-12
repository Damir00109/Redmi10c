#!/bin/bash
# Regenerate kernel.patch from the applied source tree.
# Intents-to-add the new (untracked) files first; paths that do not exist in
# this tree (e.g. fingerprint-only files in the main tree) are skipped.
set -e
cd "$(dirname "$0")/out/src/linux"
files=(
	arch/arm64/boot/dts/qcom/sm6225-xiaomi-fog-sm6115.dts
	arch/arm64/boot/dts/qcom/sm6225-xiaomi-fog.dts
	arch/arm64/boot/dts/qcom/sm6225-xiaomi-rain.dts
	arch/arm64/boot/dts/qcom/sm6225.dtsi
	drivers/input/touchscreen/fts_spi
	drivers/media/i2c/ov02b1b.c
	drivers/gpu/drm/panel/Kconfig
	drivers/gpu/drm/panel/Makefile
	drivers/gpu/drm/panel/panel-xinli-ft8006s.c
	drivers/gpu/drm/msm/dsi/phy/dsi_phy.c
	drivers/gpu/drm/msm/dsi/phy/dsi_phy_7nm.c
	drivers/misc/aw87xxx-mini.c
	drivers/misc/fs1599-mini.c
	drivers/misc/qseecom_fp.c
	drivers/misc/silead_fp.c
	drivers/misc/wl2866d.c
	drivers/pinctrl/qcom/pinctrl-khaje.c
	drivers/power/supply/sh366101_fg.c
	drivers/power/supply/smb1351_charger.c
	include/dt-bindings/sound/qcom,q6voice.h
	sound/soc/qcom/qdsp6/q6cvp.c
	sound/soc/qcom/qdsp6/q6cvp.h
	sound/soc/qcom/qdsp6/q6cvs.c
	sound/soc/qcom/qdsp6/q6cvs.h
	sound/soc/qcom/qdsp6/q6mvm.c
	sound/soc/qcom/qdsp6/q6mvm.h
	sound/soc/qcom/qdsp6/q6voice-common.c
	sound/soc/qcom/qdsp6/q6voice-common.h
	sound/soc/qcom/qdsp6/q6voice.c
	sound/soc/qcom/qdsp6/q6voice.h
	sound/soc/qcom/qdsp6/q6voice-dai.c
)
for f in "${files[@]}"; do
	if [ -e "$f" ]; then git add -N "$f"; fi
done
git diff > ../../../kernel.patch
git reset --quiet
grep -c '^diff' ../../../kernel.patch
