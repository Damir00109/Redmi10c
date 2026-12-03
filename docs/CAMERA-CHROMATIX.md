# Chromatix sensor-module bins — извлечение vendor-инициализации

Состояние на 2026-12-03. Инструмент: `tools/qti-chromatix-parser/`
(MIT, zero-dependency; CLI + drag-and-drop GUI). Парсит
`com.qti.sensormodule.*.bin` из `vendor/lib64/camera`.

## Зачем

Эти бины — родные Qualcomm `QTI Chromatix Parameter Parser V2.0.0`:
в них лежит точная инициализация сенсора, MIPI-режимы, lane-конфиг,
тайминги, а также узлы `actuatorDriver` / `EEPROMDriverData` /
`powerSetting`. Для mainline это эталон вместо угадывания регистров.

## S5KJN1 (задняя)

```text
Symbols: 2884, EEPROM: c3q_sunny_s5kjn1
Lane assign: 0x3210
Init: 37 regs; Modes: 3
Mode 0: 4080x3072 RAW10 (DT=0x2b) @30 fps, 4 lanes,
        pclk 577.60 MHz, line 5888, frame 3164, 277 regs
Mode 1: 4080x2296 RAW10 @30 fps (тот же pclk)
Mode 2: 1280x720 RAW10 @120.16 fps, pclk 558.08 MHz
```

Совпадает с рабочим mainline-драйвером (4 lanes, RAW10 4080x3072).

## OV02B1B (depth / ч/б)

```text
Symbols: 495, EEPROM: c3q_aac_ov02b1b
Lane assign: 0x0002        -> data lane 2
Init: 106 regs; Modes: 1
Mode 0: 1600x1200 RAW10 (DT=0x2b) @30 fps, 1 lane,
        pclk 66.00 MHz, line 448, frame 1238
```

Сгенерирован C-header: `docs/camera/ov02b1b-vendor-init.h`
(106 init-регистров + mode-регистры). Lane assign `0x0002`
подтверждает вендорскую раскладку: data lane 2 + clock lane 3
(совпадает с `clock-lanes = <3>; data-lanes = <2>` в DTS).

## VCM / EEPROM

В S5KJN1-бине есть узлы:

- `actuatorName` = **gt9764**;
- `actuatorDriver` (240 Б), `powerSetting` (24 Б), `regSetting`,
  `slaveAddr`, `deInitSettings`, `region`, `scenario`;
- `EEPROMDriverData` (2240 Б), `EEPROMName`, `eepromSlaveAddress`,
  `calibrationInfo`, `regSetting`.

Парсер уверенно декодирует **сенсорные** режимы/регистры, но структуры
`actuatorDriver`/`EEPROMDriverData`/`powerSetting` пока не разобраны
(это отдельные деревья; нужна спецификация Parameter Parser или
расширение парсера). Именно там лежат точный I2C-адрес VCM и раскладка
EEPROM (AWB/LSC/AF).

## Использование

```bash
python3 tools/qti-chromatix-parser/chromatix_parser.py \
  com.qti.sensormodule.c3q_sunny_s5kjn1.bin

# JSON со всеми символами/режимами
python3 tools/qti-chromatix-parser/chromatix_parser.py \
  com.qti.sensormodule.c3q_aac_ov02b1b.bin --json ov02b1b.json

# C-header для драйвера
python3 tools/qti-chromatix-parser/chromatix_parser.py \
  com.qti.sensormodule.c3q_aac_ov02b1b.bin --c-header ov02b1b.h
```

## Следующие шаги

1. **Depth**: перенести vendor init (106 regs) в `ov02b1b` драйвер/проверить
   отличия от текущей таблицы; прогнать CSID-путь `csid2/vfe2` (вендор
   использует tfe2) и сравнить счётчик байтов CSID.
2. **VCM**: разобрать `actuatorDriver`/`slaveAddr`/`powerSetting` из
   S5KJN1-бина — получить точный I2C-адрес и порядок питания; сейчас
   `cam_vaf` поднят, но subdev open даёт `ENXIO`.
3. **EEPROM/ISP**: разобрать `EEPROMDriverData`/`calibrationInfo` —
   AWB/LSC/AF-раскладка; применить в userspace ISP.
