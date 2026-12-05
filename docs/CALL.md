# Звонки (q6voice) — состояние и запуск

Обновлено: 2026-12-04. Модем Tele2, LTE, голосовой сервис QMI доступен.

## Что работает

- **Downlink (собеседник → динамик)** — проверено живым звонком:
  q6voice поднимает vocproc, звук идёт в динамик.
- **Call control** — ModemManager: создание/приём/сброс вызова,
  определение состояния.
- **Uplink (микрофон → собеседник)** — был молчаливым. Причина найдена
  (три фактора, см. ниже), исправление внесено; нужен повторный живой
  тест.

## Почему uplink молчал

Downlink и uplink — разные половины одного vocproc, и «тихий» uplink
складывался из трёх независимых проблем. Все три подтверждены кодом,
живым железом и логом:

1. **Не та схема создания vocproc (CVD).** Прошивка SM6225 не отвечает на
   запрос версии CVP (`-524`), и ядро по умолчанию включало legacy-схему.
   Она не отправляет TX endpoint format/channel info и topology commit —
   без них DSP не знает, как читать микрофонный порт. В DT добавлен
   `qcom,cvd-v2.3`; теперь отправляются `TX channel info`,
   `TX media format` и `topology commit` (в dmesg нет ошибок, `vocproc tx
   unmute: 0`, `stream tx unmute: 0`).

2. **TX topology по умолчанию — EC/NS без калибровки.** `q6voice` стартует
   с `VSS_IVOCPROC_TOPOLOGY_ID_TX_SM_ECNS` (`0x10F71`, 69489). Это
   single-mic echo/noise suppression, которому нужна калибровка Xiaomi
   (ACDB). В mainline калибровки нет — DSP отдаёт на дальний конец
   **тишину**, хотя stream формально unmuted. Surya-порт делает то же:
   в его README прямо сказано, что topology по умолчанию «sends the far
   end silence without Xiaomi's calibration». Рабочее значение —
   pass-through `0x10F70` (69488). `raincall prepare` выставляет его
   **до** открытия voice PCM (topology читается при создании vocproc).

3. **Несовпадение частоты AFE-порта и endpoint.** `q6cvp` создаёт
   endpoint с `sample_rate=48000`, `tx_channels=1`, `mono_channel=FL`
   (1). Наш uplink-capture раньше шёл на 8 кГц (как hostless PCM
   `hw:0,4`), поэтому AFE-порт `TX_CODEC_DMA_TX_3` работал на 8 кГц, а
   vocproc ждал 48 кГц. Теперь `voice_uplink` берёт частоту из
   `/sys/module/q6cvp/parameters/sample_rate` (по умолчанию 48 кГц),
   1 канал. Проверено: `hw:0,0` открывается на 48000 Гц, 1 канал,
   RMS ~63.

Дополнительно важно: uplink-capture должен **реально работать до**
создания voice-сессии (DSP читает порты в момент старта vocproc), а не
быть только `prepare`. `raincall` запускает uplink, ждёт `capture
running` и лишь затем открывает `hw:0,4`.

## Компоненты

- Ядро: `q6voice`/`q6cvp`/`q6cvs`/`q6mvm`/`q6voice-dai`, APR-сервисы
  `0x09/0x0A/0x0B`, hostless `VoiceMMode1`, PCM **`hw:0,4`**,
  DT-свойство `qcom,cvd-v2.3` на узле `q6voicedai`.
- Userspace:
  - `/usr/local/sbin/raincall` — обёртка над `mmcli` + PCM + маршруты +
    topology;
  - `/usr/local/bin/voice_pcm` — открывает `hw:0,4` IN+OUT (стартует
    vocproc);
  - `/usr/local/bin/voice_uplink` — 1-канальный capture `hw:0,0` на
    частоте q6cvp, держит AFE-порт микрофона `TX_CODEC_DMA_TX_3`
    активным.
  - `rain-voice-topology.service` — при boot ставит TX topology
    `0x10F70` и выбирает TX3, чтобы voice-путь был готов даже без
    `raincall` (если voice PCM откроет другой клиент).
- Источники: `tools/call/`, сборка: `tools/call/build.sh [--push]`.

## Параметры q6cvp

```
/sys/module/q6cvp/parameters/sample_rate  = 48000
/sys/module/q6cvp/parameters/tx_channels  = 1
/sys/module/q6cvp/parameters/rx_channels  = 2
/sys/module/q6cvp/parameters/mono_channel = 1   (FL)
```

`mono_channel=3` (FC) — историческая ошибка downstream: vocproc не
находит FC-канал в порту, uplink снова молчит. Оставлять 1 (FL).

## Использование

```sh
raincall prepare          # динамик + микрофон + VoiceMMode1 + TX topology
raincall monitor          # авто-старт PCM на активном звонке
raincall dial <номер>     # исходящий + monitor
raincall answer           # принять входящий
raincall hangup           # сбросить все
raincall status           # список вызовов
```

`monitor` можно держать в фоне (обычно это делает
`raincall-monitor.service`):

```sh
nohup raincall monitor >/tmp/raincall-monitor.log 2>&1 &
```

PulseAudio `raincall` останавливает сам на время звонка и возвращает
после него: PA держит UCM-профиль карты и может перебить voice-маршруты,
но между звонками он нужен для медиа и рингтона.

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
- Topology: `VoiceMMode1 TX Topology` = **69488** (`0x10F70`), RX —
  69495 (`0x10F77`) по умолчанию.

## Статус теста

Живой звонок на +7 916 085 00 53 (2026-12-04, до исправления): **downlink
слышен, uplink молчал**. После разбора внесены все три исправления:
`qcom,cvd-v2.3`, TX topology `0x10F70`, uplink 48 кГц/1 канал с
ожиданием старта. Повторный живой звонок ещё не делали (по просьбе
пользователя звонки не совершались).
