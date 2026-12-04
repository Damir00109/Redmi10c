# Звонки (q6voice) — состояние и запуск

Обновлено: 2026-12-04. Модем Tele2, LTE, голосовой сервис QMI доступен.

## Что работает

- **Downlink (собеседник → динамик)** — проверено живым звонком:
  q6voice поднимает vocproc, звук идёт в динамик.
- **Call control** — ModemManager: создание/приём/сброс вызова,
  определение состояния.
- **Uplink (микрофон → собеседник)** — был молчаливым; причина известна
  и обойдена (см. ниже), нужен повторный живой тест.

## Компоненты

- Ядро: `q6voice`/`q6cvp`/`q6cvs`/`q6mvm`/`q6voice-dai`, APR-сервисы
  `0x09/0x0A/0x0B`, hostless `VoiceMMode1`, PCM **`hw:0,4`**.
- Userspace:
  - `/usr/local/sbin/raincall` — обёртка над `mmcli` + PCM;
  - `/usr/local/bin/voice_pcm` — открывает `hw:0,4` IN+OUT (стартует
    vocproc);
  - `/usr/local/bin/voice_uplink` — 1-канальный capture `hw:0,0`,
    держит AFE-порт микрофона `TX_CODEC_DMA_TX_3` активным.
- Источники: `tools/call/`, сборка: `tools/call/build.sh [--push]`.

## Важный quirk uplink

На SM6225/SM7150 (как и на surya) дальний конец **не слышит ничего**,
пока во время звонка не запущен **реальный 1-канальный capture** на
AFE-порту микрофона (`TX_CODEC_DMA_TX_3`). Подготовки PCM недостаточно;
2-канальный capture тоже не подходит. Поэтому `raincall` при активном
вызове запускает:

1. `voice_uplink 0 0` — `hw:0,0`, 1 канал, Mic UCM → стартует TX3;
2. `voice_pcm 0 4` — `hw:0,4` IN+OUT → стартует vocproc.

При завершении вызова оба процесса убиваются.

## Использование

```sh
raincall prepare          # динамик + микрофон + VoiceMMode1 routes
raincall monitor          # авто-старт PCM на активном звонке
raincall dial <номер>     # исходящий + monitor
raincall answer           # принять входящий
raincall hangup           # сбросить все
raincall status           # список вызовов
```

`monitor` можно держать в фоне:

```sh
systemctl stop pulseaudio.service pulseaudio.socket
nohup raincall monitor >/tmp/raincall-monitor.log 2>&1 &
```

PulseAudio лучше остановить: он держит UCM/микшеры и может перебить
voice-маршруты.

## Call control через ModemManager

- создать: `mmcli -m 0 --voice-create-call="number=+7..."`;
- стартовать: `mmcli -m 0 --call=/org/freedesktop/ModemManager1/Call/N --start`;
- принять: `mmcli -m 0 --call=... --accept`;
- сбросить: `mmcli -m 0 --voice-hangup-all`.

Опция именно **`--call`**, не `--voice-call` (иначе `no actions specified`).
Состояние в `mmcli -m 0 --voice-list-calls` — в скобках:
`outgoing (dialing)`, `incoming (ringing-in)`, `active`.

## Маршруты

- Динамик: `rain-ucm speaker on` → `RX_CODEC_DMA_RX_1` → `RX_MACRO RX2`
  → AUX/AW87xxx; voice-микшер `RX_CODEC_DMA_RX_1 Voice Mixer VoiceMMode1`.
- Микрофон: `rain-ucm mic on` → `TX_CODEC_DMA_TX_3`/SWR_MIC0/ADC1;
  voice-микшер `VoiceMMode1 Capture Mixer TX_CODEC_DMA_TX_3`.

## Статус теста

Живой звонок на +7 916 085 00 53: **downlink слышен**, uplink был
молчаливым. Добавлен `voice_uplink` (1-канальный capture `hw:0,0`);
повторный звонок после этого ещё не делали.
