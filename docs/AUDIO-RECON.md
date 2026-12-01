# AUDIO-RECON.md — разведка аудио-тракта (2026-11-18)

Read-only разведка. Звук на устройстве НЕ включался. Источники:
живой Android через `adb`+`su` (LineageOS, слот A), вендорное дерево
`/mnt/931/LIneageOS/kernel_sm6225`, los24 configs, `kernel.patch`,
`docs/AUDIO.md` (ТЗ) + восстановленная из git-истории прошлая
аудио-документация (`recon/prev-audio/`).

Сырые артефакты: `recon/` (device-dt-decoded.txt, fog-dts.txt,
sm6225-dtsi-patch.txt, prev-audio/ — полный слепок docs/audio@5fb671e).

## 0. Поправки к ТЗ (docs/AUDIO.md)

| Утверждение в ТЗ | Факт |
|---|---|
| «2 слейва: RX-мастер a610000, VA/TX-мастер a740000» | a610000/a740000 — это **SWRM register bases**. Макросы: rx-macro@**a600000**, tx-macro@a620000, va-macro@a730000. VA-мастер несёт **TX**-слейв wcd937x, RX-мастер — **RX**-слейв. |
| «внешний PA Awinic aw87xxx» | Точно: **AW87390** (chipid 0x76, pid_76), i2c-0 `0-0058`, вендорская прошивка `/vendor/firmware/aw87xxx_acf.bin` ≡ наш `acf_android.bin`. |
| «FSA4480 (коммутация гарнитуры/динамика)» | **Отключён**: в `bengal-audio-overlay.dtsi` нода `fsa4480@42` имеет `status="disable"` (и `wsa881x-i2c-codec@e/@44` тоже disable). На плате его нет/не используется. |
| «MBHC (кнопки гарнитуры)» | DT-флаги есть (`msm-mbhc-hphl-swh/gnd-swh=1`), но реальный jack-путь через FSA4480 выключен — MBHC на этом SKU под вопросом. |
| «ACDB не работает» | Не в ТЗ, но из истории: ACDB/ASM-volume отсутствуют → остаточный шум кодека и «громче Android». Известное ограничение, не блокер. |

## 1. Живое устройство (Android, проверено 2026-11-18)

- `adb` → LineageOS (`bengal-idp-snd-card`), kernel `4.19.157-perf`, **CONFIG_DEBUG_FS не собран** → regmap-poke на Android невозможен; debugfs-план ТЗ («снять дампы регистров в Android») **не сработает без пересборки ядра 4.19 с DEBUG_FS**. Альтернативы: tracefs (`/sys/kernel/tracing`, смонтирован) — есть события `asoc/snd_soc_dapm_*`; DAPM-виджеты/маршруты снимаются через них или через tinymix.
- SoundWire: `swr0` = va_swr_master @0xa740000 (slave `wcd937x-slave.a01170223` = TX), `swr1` = rx_swr_master @0xa610000 (slave `.a01170224` = RX). Совпадает с нашим dtsi (имена swr0/swr1 у нас наоборот — у нас swr0=RX@a610000, swr1=VA@a740000; это нормально, адреса решают).
- i2c: `0-0058 aw87xxx_pa` (биндится), `0-0034 fs15xx` — **драйвер зарегистрирован, но чип NACK'ает** (см. prev-audio/SPEAKERS.md: чип не распаян → драйвер не нужен). `fs15xx` в нашем DT оставлен `okay` — безвреден, но можно disable.
- `/proc/asound`: card0 `bengal-idp-snd-card`, ~50 PCM (MultiMedia1-10, Voice/VoIP, CDC_DMA Hostless, Listen N и т.д.). Playback через FE **MultiMedia1** (pcm0p, 48 кГц S24_3LE stereo).
- AFE backend'ы (vendor q6afe-v2.h, IDX): RX_CODEC_DMA_RX_0=170(0xB030), RX_1=172(0xB032) … TX_CODEC_DMA_TX_3=177(0xB037). Апстрим `q6afe.c` поддерживает все RX/TX_CODEC_DMA порты (проверено по v6.17 исходнику).

## 2. Вендорный DT (прочитан полностью)

Файлы: `bengal-audio.dtsi` + `bengal-audio-overlay.dtsi` (khaje.idp include-цепочка: `rain-khaje-idp-nopmi-overlay.dts` → `rain.dtsi` → `khaje-idp.dtsi` → `khaje.dtsi` → audio dtsi). Живой DT с устройства выгружен в `recon/device-dt-decoded.txt` — совпадает.

Ключевое:
- `bolero-clk-rsc-mngr`: 6 клоков — tx_core 0x30c@19.2M, tx_npl 0x30d, rx_core 0x30e@22.5792M, rx_npl 0x30f, va_core 0x30b@19.2M, va_npl 0x310. `fs-gen-sequence` = 0x3000/1, 0x3004/1, 0x3080/2; muxsel rx=0x0a5640d8, va=0x0a7a0000.
- RX-master `swr-port-mapping`: 5 портов (HPH_L,HPH_R,CLSH,COMP_L/R,LO,DSD_L/R); VA-master: 3 порта (ADC1-4, DMIC0-7).
- `qcom,rx_swr_ch_map` / `qcom,tx_swr_ch_map` в `wcd937x-codec` — таблицы раскладки портов кодека (перенесены в наш fog.dts как rx/tx-port-mapping + channel-mapping).
- Пины SWR: rx_clk=gpio3, rx_data=gpio4(+data1=gpio5), va/tx_clk=gpio0, tx_data=gpio1/2 — func1; wsa_mclk=gpio18 (нужен только WSA881x — disabled).
- `lpi_pinctrl@ac40000` reg=0xa7c0000 — совпадает с нашим `lpass_tlmm`.
- Питание кодека: vdd-rxtx/vddpx = L9A 1.8V, vdd-buck = L14A 1.8V 650мА; micbias 2.7В ×3.

## 3. Mainline-сторона (kernel.patch + sm6225.dtsi + fog.dts)

Уже есть (собрано ранее, микрофон работает):
- Весь LPASS-блок в `sm6225.dtsi`: lpass_tlmm, rx/tx/va macros, swr0/swr1 с khaje-значениями портов (`ports-word-length` и пр.), lpass_audiocc, lpasscc, ADSP remoteproc + APR(q6core/q6afe/q6asm/q6adm) + q6afecc.
- `sm6225-xiaomi-fog.dts`: wcd937x codec + rx/tx SWR-слаги + sound-карта `fairphone,fp5-sndcard` с **одним** capture dai-link (MultiMedia1 ↔ TX_CODEC_DMA_TX_3 через wcd937x tx + swr1 + tx_macro).
- `drivers/misc/aw87xxx-mini.c` — sysfs-драйвер PA (профили music/voice/fm/receiver/off; NOTE: у вендора есть ещё **Bypass** — в нашем списке его нет).
- Патчи драйверов: `soundwire/qcom.c` (SSP period=6 для 50×16, HCTL div2-gate, khaje port-count), `lpass-va-macro.c` (ver_10→codec v2.1), `wcd937x.c` (compatible `qcom,wcd937x-codec`), `pinctrl-lpass-lpi.c` (slew reg offset).
- Config: SND=y, WCD937X(+SDW), LPASS RX/TX/VA_MACRO, QDSP6, WCD_CLASSH/MBHC — всё нужное включено.

Чего НЕТ (работа впереди):
- **Playback dai-link(и)**: MultiMedia1 ↔ `RX_CODEC_DMA_RX_1` (динамик, backend 0xB032) и/или `RX_CODEC_DMA_RX_0` (наушники, 0xB030). Codec-цепочка по аналогии с capture: `<&wcd937x 0>, <&swr0 0>, <&lpass_rx_macro 0>` (индекс 0 = RX-половина; capture использует 1 = TX). Проверить точный формат multi-dai у fp5-sndcard.
- audio-routing для AUX/HPH: сейчас только AMIC1/TX SWR_INPUT0. Нужны записи вида `"AUX", ...`/`"HPHL"`, ... — по вендорскому маршруту `IN3_AUX→AUX_OUT`, `SpkrMono WSA_IN→AUX` (WSA нет — возможно endpoint "AUX" достаточно + amixer'ы).
- Kcontrol'ы тракта динамика (`RX_MACRO RX2 MUX`, `RX INT2_1 MIX1 INP0`, `AUX_RDAC Switch`, `AUX PATH Mode`, `RX_RX2 Digital Volume`) — ANDROID-ROUTES утверждал «есть»; перепроверить `amixer contents` на нашей карте.
- Включение PA: у нас misc-драйвер + sysfs `mode`/profile — нет ASoC-виджета/jack; на Android `aw87xxx_spk_switch` — ALSA-контрол. Для PA on/off по сценарию — обёртка или DAPM-виджет.
- FS1599: **не нужен** (не распаян, prev-audio доказано на железе).
- ACDB/ASM-volume: отсутствуют → известный остаточный шум + «громче Android» (NOISE-ANALYSIS.md).

## 4. Эталон Android (маршруты, из prev-audio)

- **Динамик**: MultiMedia1 → `RX_CDC_DMA_RX_1 Audio Mixer` =1 → RX_MACRO RX2 MUX=AIF2_PB → RX INT2_1 MIX1 INP0=RX2 → AUX PATH Mode=HP_MODE → AUX_RDAC Switch=1 → AUX_OUT аналог → AW87390 (profile Music) → спикер. Цифровая громкость в DSP (ASM), микшеры кодека не трогаются.
- **Наушники**: другой BE `RX_CDC_DMA_RX_0` → AIF1 → RX0/RX1 → INT0/INT1 → HPHL/HPHR_RDAC + COMP; class-H (`RX HPH Mode`, `RX INTx DEM MUX=CLSH_DSM_OUT`); импеданс-измерение MBHC.
- **Разговорный (earpiece)**: `EAR_RDAC`, `EAR PA GAIN`, вход INT1/INT0, BE RX_0 — звонок не снят, маршрут есть в mixer_paths.
- **Микрофон (уже работает у нас)**: AMIC1 → ADC1 → TX SWR_MIC0 → DEC0 → TX_AIF1_CAP → TX_CODEC_DMA_TX_3 (0xB037) → MM1. Kcontrols из CAPTURE.md.
- PCM-формат backend: **S24_3LE 48 кГц** (pcm_hw.txt). Проверить, что q6afe/dai согласует такую же ширину на RX-портах.

## 5. Прошлая история (восстановлено из git)

`recon/prev-audio/` = `docs/audio/` @5fb671e: ANDROID-ROUTES.md (дампы микшера Android по сценариям), SPEAKERS.md (железо), CAPTURE.md (mic bring-up + зависание), NOISE-ANALYSIS.md, mixer_paths.xml, android-live.dts, capture/* (миксер-дампы, dmesg, aw87 reg-дампы, acf_android.bin, asoc-dump.c).

Ключевые выводы оттуда:
- Корень старого hard-lockup найден и исправлен: lpi_pinctrl голосовал не тот power-domain; фикс — va_macro как fsgen (`fsgen` clock в rx/tx) + `pm_runtime_forbid` у макросов. В текущем dtsi это присутствует (clock-names "fsgen" = &lpass_va_macro).
- ⚠️ `lpass_tlmm` до сих пор голосует `LPASS_HW_DCODEC_VOTE` с комментарием «vendor = DCODEC» — **противоречит выводу CAPTURE.md** (vendor = MACRO_VOTE/блок 0x3). Открытый вопрос — проверить при первом включении rx_macro.
- Порядок включения у вендора: adsp → bolero-clk-rsc → va→rx→tx macros → wcd937x+slaves → card. У нас порядок определяет probe-defer.
- Точка отказа на заморозке stable: FE↔BE через q6routing давал EIO; для TX-пути решено (mic работает). Для RX — тот же механизм, проверять.

## 7. Статус 2026-11-18: playback dai-link добавлен, проверено на железе

Изменение (только `kernel.patch`, fog.dts):
- `audio-routing` += `"IN3_AUX", "AUX_OUT"` (маршрут RX macro → кодек, как у вендора).
- Новый `wcd-playback-dai-link`: codec `<&wcd937x 0>, <&swr0 0>, <&lpass_rx_macro 1>`
  (rx_macro_rx2 = AIF2_PB — динамик), cpu `<&q6afedai RX_CODEC_DMA_RX_1>` (0xB032),
  platform `<&q6routing>`. HPH-маршрут (RX_CODEC_DMA_RX_0 → rx_macro_rx1) пока не добавлен.

Сборка `./build.sh` → `out/boot-display-console-rescue.img` (53.4 МиБ),
`fastboot set_active b` + `fastboot boot`. **Без воспроизведения.**

Результат на устройстве:
- Карта `XiaomiRedmi10C` зарегистрирована, `pcm0p MultiMedia1` на месте.
- Оба SWR-слайва wcd937x bound (sdw:2:…:4 и sdw:3:…:3).
- Микшеры на месте: `RX_CODEC_DMA_RX_1 Audio Mixer MultiMedia1`, `RX_MACRO RX2 MUX`,
  `RX INT2_1 MIX1 INP0`, `AUX_RDAC Switch`, `RX_RX2 Digital Volume` и т.д.
- dmesg: ни oops/WARNING/lockup/SWR-ошибок. Единственное новое vs baseline —
  4× `Impedance detect ramp error` при пробе кодека (~7.3с, MBHC; в Ubuntu-baseline
  отсутствует — вероятно гонка тайминга rescue-бута, не связано с dai-link).
  `qcom-q6afe Unknown cmd` — известный бенигн (есть и в baseline).

Дальше: включить тракт (`RX_CODEC_DMA_RX_1 Audio Mixer MultiMedia1`=1 при стриме —
DPCM сделает сам) + kcontrol'ы (`RX_MACRO RX2 MUX`=AIF2_PB, `RX INT2_1 MIX1 INP0`=RX2,
`AUX PATH Mode`, `AUX_RDAC Switch`, `RX_RX2 Digital Volume`) + aw87xxx profile music →
тестовый WAV. Часть enum-mux'ей DAPM выберет сама (активен только RX2), но
`RX INT2_1 MIX1 INP0` может потребовать ручной установки — проверить при первом стриме.

Ubuntu-образ (`rootfs/out/boot-linux.img`, тот же kernel.patch): `fastboot boot` →
`is-system-running: running`, 0 failed units, карта и все контролы на месте.
Те же 4× `Impedance detect ramp error` (не rescue-специфично). Внимание: контрола
`AUX PATH Mode` в mainline wcd937x **нет** (вендорский class-H path-mode не
экспортирован) — при включении AUX-тракта проверить, не нужен ли он.

## 6. Открытые вопросы / следующий шаг

1. ~~Подтвердить kcontrol'ы RX-тракта~~ — **подтверждено** (см. §7): все контролы на месте.
2. Добавить playback dai-link(и) в fog.dts + audio-routing; собрать; `fastboot boot`; смотреть dmesg (DAPM path, SWR enumeration, q6afe port open, XRUN).
3. Проверить формат/ширину данных RX_CODEC_DMA (S24_3LE?) — при необходимости `snd_soc_dai_set_fmt`/тюнинг в dai-link.
4. PA: `echo music > /sys/bus/i2c/devices/0-0058/mode` (или как там sysfs называется — проверить у aw87xxx-mini) + `AUX_RDAC Switch`=1 → тестовый WAV.
5. RX slave port/channel-mapping в fog.dts помечен как выведенный — сверить с вендорским `qcom,rx_swr_ch_map` (bengal-audio-overlay.dtsi:116-120) при отладке SWR.
6. lpass_tlmm DCODEC_VOTE vs MACRO_VOTE — решить по факту (п.5 из CAPTURE.md).
7. Для Android-side register-эталона debugfs нет — альтернатива: tracefs asoc-события + tinymix-дампы (как делал mixdump), либо пересборка 4.19 с DEBUG_FS (дорого).

## 8. Первый стрим на динамик (2026-11-19)

Эталон снят с Android (tinymix, `recon/playback/tinymix_android_*.txt`):
- speaker-путь: `RX_CDC_DMA_RX_1 Channels=One`, `RX_MACRO RX2 MUX=AIF2_PB`,
  `RX INT2_1 MIX1 INP0=RX2`, `RX INT2_1 INTERP=RX INT2_1 MIX1`,
  `AUX_RDAC Switch=On`, `RX_RX2 Digital Volume=79`, `AUX PATH Mode=HP_MODE`,
  `AUX_HPF Enable=On` (дефолт On на Android!), aw87xxx включает профиль сам
  по DAPM-событию AUX PGA (`aw87xxx_spk_mode 11` в dmesg, `afe_close port 0xb032`).
- На mainline `AUX PATH Mode` отсутствует; aw87xxx-mini включает вручную через
  `/sys/bus/i2c/drivers/aw87xxx-mini/2-0058/mode` = `music`.

Linux (`boot-linux.img`, `fastboot boot`, Ubuntu): выставлены
`RX_CODEC_DMA_RX_1 Audio Mixer MultiMedia1`=on, `RX_MACRO RX2 MUX`=AIF2_PB,
`RX INT2_1 INTERP`=MIX1, `RX INT2_1 MIX1 INP0`=RX2, `RX_RX2 Digital Volume`=79,
`AUX_RDAC Switch`=on, **`AUX_HPF Switch`=on** (на Android включён по умолчанию —
на Linux был выключен, добавлено по эталону), aw87xxx mode=music.

Результат:
- `aplay -D hw:XiaomiRedmi10C` S16_LE/48k стерео: exit 0, 30 c тишины и
  3-секундный тон 1 кГц — **без ошибок** (нет oops/WARNING/SWR-ошибок/XRUN).
- DAPM во время стрима: вся цепочка On — `RX_MACRO RX2 MUX → RX_RX2 →
  RX INT2_1 MIX1 → INTERP → INT2 SEC MIX → INT2 MIX2 → AUX_OUT` (macro) →
  `IN3_AUX → RX3 → RDAC4 → AUX_RDAC → AUX PGA → AUX` (codec).
- Формат hw: только `S16_LE`, `S24_LE` (S24_3LE НЕ поддерживается — Android
  использовал S24_3LE, у нас придётся S16/S24_LE или править q6afe).
- Regmap-дампы macro+codec во время стрима: `recon/playback/*.txt`.
- Замечено: `SWR Port collision detected` (a610000) однажды при открытии
  стрима после бутa (~35 c, до нашего aplay — источник неясен, возможно
  pipewire/probing); при повторных стримах не повторялось.
- Открыто: слышен ли реально звук на динамике (PA/AUX аналоговый тракт) —
  нужна проверка ухом; AUX_HPF=on добавлен именно для этого.
 
## 9. Глубокий анализ после «ора звука» (2026-11-19, звук НЕ включался)

### 9.1 Эталон fog (Android tinymix-дампы idle vs playback — снято на живом устройстве)

Playback speaker-путь (tinyplay, MultiMedia1) меняет РОВНО 6 контролов:

| Контрол | idle | playback |
|---|---|---|
| RX_MACRO RX2 MUX | ZERO | AIF2_PB |
| RX INT2_1 MIX1 INP0 | ZERO | RX2 |
| RX INT2_1 INTERP | ZERO | RX INT2_1 MIX1 |
| RX_CDC_DMA_RX_1 Audio Mixer MultiMedia1 | "1 0" | "1 0" (FE-линк) |
| AUX PATH Mode | NORMAL_MODE | HP_MODE |
| AUX_RDAC Switch | Off | On |

Остаются дефолтными и НЕ трогаются: `RX_RX2 Digital Volume=84` (НЕ максимум!),
`AUX_HPF Enable=On` (дефолт вендорного кодека), `RX HPH Mode=CLS_AB` (значение fog init),
`RX_HPH_PWR_MODE=ULP`, все HPHL/HPHR/EAR_RDAC=Off, CLSH/DSD/LO=Off.

### 9.2 Что мы делали не так (причина «ора»)

1. `RX_RX2 Digital Volume` выкручен в 124/100% — Android держит ~79-84.
2. `LO Switch` + HP_MODE включали одновременно, DAPM-тракт не сверен.
3. В DAPM-дампе оказались `On`: RDAC1/RDAC2/RX1/RX2/HPHL/HPHR/HPH* — весь
   HPH-тракт был запитан при «динамике». На Android он мёртв.
4. `RX HPH Mode` на Linux НЕ выставлялся — важен для AUX PA (см. 9.3).

### 9.3 Найденные «подводные камни» (хакер-анализ)

**A. `RX HPH Mode` enum на mainline — метки перепутаны относительно режимов.**
`rx_hph_mode_mux_text` в mainline wcd937x.c:
`{NORMAL=0, INVALID=1, HIFI=2, LP=3, AB=4, LOHIFI=5, ULP=6, AB_LP=7, AB_HIFI=8}`.
Но `put()` сохраняет **item index** как `hph_mode`, который далее передаётся в
`wcd_clsh_ctrl_set_state` как `enum wcd_clsh_mode` с ДРУГИМ порядком:
`{NORMAL=0, HIFI=1, LP=2, AB=3, LOHIFI=4, ULP=5, AB_HIFI=6, AB_LP=7, AB_LOHIFI=8, NONE=9}`.
Итог: item i → реальный режим i, т.е. выбор "CLS_AB" (item4) даёт LOHIFI,
"CLS_H_ULP" (item6) даёт AB_HIFI. Чтобы получить **реальный CLS_AB (mode=3)**
нужно выбрать item index 3 — текст "CLS_H_LP". (Vendor enum у fog:
INVALID,HIFI,LP,AB,LOHIFI,ULP,AB_HIFI — индексы совпадают с wcd_clsh_mode,
поэтому у них всё консистентно.)

Влияние на AUX-путь: `wcd937x_enable_aux_pa` ставит BIT1 `WCD937X_ANA_RX_SUPPLIES`
(aux pa supply), только если `hph_mode == CLS_AB || CLS_AB_HIFI`, и BIT2 для
всех кроме CLS_H_HIFI. При hph_mode=0 (дефолт mainline) BIT1 НЕ ставится —
Android при AUX PA имел CLS_AB → BIT1=1. Это реальная разница в питании PA.

**B. AUX_PATH Mode HP_MODE vs NORMAL_MODE.** Пишет PATH_MODE bit6 + AUX_AUXPA
bit4, управляется aux_path_mode_put. На AUX-пути vendor ставит HP_MODE при
воспроизведении (class-H PA), NORMAL при idle.

**C. AUX_HPF Enable** — mainline по умолчанию 0 (выключен), вендор 1 (включён).
На AUX/HPI/HDMI-путях HPF требуется — у нас был выключен.

**D. RX_INT2_1 INTERP / RX_INT2_1 VBAT** — vendor DAPM-роуты есть
("RX INT2_1 INTERP"→AUX, "RX INT2_1 VBAT"→AUX в lpass-rx-macro.c ~2390).
Mainline wcd937x routes: `"IN3_AUX","AUX_OUT"` только; DAPM-путь
AUX_OUT→IN3_AUX→AUX→LO выглядит целым, но надо проверить что
RX INT2_1 VBAT (bias для AUX) поднимается — в vendor он отдельный виджет.

**E. Channel mask**: Android "One channel" → mono по RX2. У нас aplay -c2
stereo — может маппить на RX2+RX3, лишний канал. Для точного соответствия
играть `-c1` или настроить channel map.

**F. aw87xxx**: Android вешает профиль на DAPM-виджет AW87XXX_DEV_1
(Pre-PMU→off? Post-PMU→music; Pre-PMD→off? Post-PMD→off) — автоматом при
включении тракта. У нас ручной `mode=` — источник щелчков и рассинхрона.
Порядок у vendor: кодек bias/PA включается → POST_PMU → PA music →
играем; перед PMD → PA off → потом кодек гаснет.

**G. RX_HPH_PWR_MODE**: ULP=0 — совпадает с дефолтом mainline, ок.

**H. Остальные выходы**: при AUX playback Android НЕ включает HPHL/HPHR/EAR/
LO-микшерные свитчи — только AUX_RDAC + AUX PATH. Значит LO Switch=On у нас
был лишним? Нет — LO Switch это порт данных AUX→SWR (IN3_AUX = AUX_OUT по
SW), в Android LO не выставляется явно, но виджет LO в DAPM включает
snd-soc-dummy? Проверить: на Android tinymix нет "LO Switch" контрола —
это mainline-специфичный виджет (codec port). Нужен для прохождения данных,
но должен быть единственным включённым портом.

### 9.4 Безопасный рецепт Linux-playback (соответствие fog-эталону)

Микшеры (до старта aplay, volume=дефолт ~79-84, не трогать):
1. `RX_MACRO RX2 MUX = AIF2_PB`
2. `RX INT2_1 MIX1 INP0 = RX2`
3. `AUX_RDAC Switch = 1`
4. `AUX PATH Mode = HP_MODE` (0=NORMAL,1=HP — порядок как в mainline тексте)
5. `RX HPH Mode = CLS_H_LP` ← item3 = реальный CLS_AB (см. 9.3.A)
6. `AUX_HPF Enable = 1` (если на rx-macro карточке)
7. `LO Switch = 1` — единственный включённый выходной порт
8. явно `off`: HPHL Switch, HPHR Switch, HPHL/HPHR RDAC, EAR Switch/RDAC,
   RX_COMP*_*, CLSH Switch, DSD Switch, HPHL/HPHR Volume в 0
9. `RX_CDC_DMA_RX_1 Audio Mixer MultiMedia1` — как выставляет ALSA (mono!)
PA: `mode=off` → старт aplay → +0.5-1с → `mode=music` → конец → `mode=off`.

### 9.5 План проверки (без звука → потом тихий тест)

1. Применить рецепт 9.4, проверить `cat /sys/kernel/debug/asoc/.../dapm`
   — должны быть On ТОЛЬКО: AIF2_PB→RX2→RX_INT2_1 MIX1→INTERP→SEC→MIX2→AUX_OUT→IN3_AUX→AUX→LO→AW87XXX; HPH-ветка Off.
2. Сравнить regmap-кодека/макроса с тем, что должно получиться из vendor-кода
   (wcd937x_reset + enable_* callbacks) — ручной diff по известным битам.
3. Только потом: `aplay -c1 -r48000` короткий тихий файл, volume ~дефолт.
4. Дальше — headphone-путь отдельно (RX_CODEC_DMA_RX_0/AIF1 → HPHL/HPHR).

## 10. Гонка за постоянным шумом (2026-11-19, вечер)

Симптом: после клик-фикса (`tools/speaker-play.sh`) звук «хороший», но на всём
протяжении (включая цифровую тишину) идёт постоянный шум, не зависящий от
цифровой громкости, class-H режима и mono/stereo → шум в аналоговом тракте
кодек→PA или в шумовом пороге, а не в сигнале.

### 10.1 Что проверено и исключено

- **DAPM-маршрут**: при воспроизведении On только AUX-ветка
  (RX2→INT2_1→AUX_OUT→IN3_AUX→AUX→LO→AW87XXX); HPHL/HPHR/EAR строго Off.
- **Codec reg_defaults**: дифф таблиц `wcd937x_defaults` vendor vs mainline —
  различия только в `ANA_EAR` (0x40 vs 0x00) и `MBHC_TEST_CTL` (0x30 vs 0),
  к AUX не относятся.
- **RX-macro vs vendor `rx_macro_enable_interp_clk`**: полностью эквивалентно
  (DSM-регистр для AUX = RX2 DSM_CTL 0x054C в обоих; версия кодека VA-macro
  = 2.1 → stride 0x80/stride2 0xC, карта сходится).
- **wcd937x codec AUX events**: `aux_dac_event`/`enable_aux_pa`/`aux_path_mode`
  идентичны vendor (биты 6/7 ANA_RX_SUPPLIES уже есть — upstream-фикс в дереве).
- **Class-H FSM для AUX** (wcd-clsh-v2 v3-функции): пишет те же регистры, что
  vendor `wcd_clsh_state_aux`.
- **aw87xxx profile**: финальное состояние регистров нашего `music`-профиля
  совпадает с Android-dump `aw87_play.txt` (кроме 0x60 SYSINT — read-only
  статус: у нас 0xCA=UVLOI+OTNI+STARTOKI+PORNI, у Android 0x9C=UVLOI+ADAP_CPI+
  STARTOKI+OVP1I — разные latched-флаги, конфиг не отличается).
- **WSA881x**: в vendor DT `status="disable"` — не используется.
- **VBAT/BCL**: Android `RX AUX VBAT Enable = 0` — не нужен.
- **Vendor speaker path (mixer_paths.xml)**: `RX_CDC_DMA_RX_1 Channels=One`,
  `RX_MACRO RX2 MUX=AIF2_PB`, `RX INT2_1 MIX1 INP0=RX2`, `AUX_RDAC=1`,
  `RX_RX2 Digital Volume=79`, `aw87xxx_spk_switch=Music`, `AUX PATH Mode=HP_MODE`.
  Всё воспроизведено.

### 10.2 Найденный и исправленный баг

`rx_macro_config_classh()` INTERP_AUX: `update_bits(CFG0_RX2, DLY_Z_EN_MASK
=BIT(3), 1)` — значение 1 & маска 0x08 = 0 → бит DLY_Z **сбрасывался** вместо
установки (vendor пишет 0x08). Подтверждено regmap-дампом: было CFG0=0x10,
стало 0x18. **Шум не изменился** — DLY_Z влияет на class-H переходы, а не на
шумовой порог.

### 10.3 Оставшиеся гипотезы (по убыванию)

1. **ACDB/ADSP-обработка**: Android гоняет поток через ADSP с ACDB-калибровкой
   (лимитер/гейт/эквалайзер для speaker device). Mainline q6asm = passthrough.
   Если шумовой порог — это шум кодека/PA, Android может маскировать его
   DSP-гейтом. Тест: проиграть тишину в Android и послушать шумовой порог.
2. **Runtime-регистры кодека**, которые vendor пишет вне mixer-контролов
   (ACDB record-значения, analog gain trims). Нужен дамп `wcd937x_csr` regmap
   во время playback на Linux vs ожидания из vendor-кода.
3. **RX3-mute event** (`WCD_BOLERO_EVT_RX_MUTE` в enable_aux_pa) — есть только
   userspace-обход; не влияет на шум в установившемся режиме.
4. AUX PDM watchdog (`aux_pdm_wd_int`) — upstream RFC упоминает ложные
   срабатывания; в dmesg не видно, но стоит проверить IRQ count.

## 11. Гипотеза FS1599 smart-boost (2026-11-19)

### Симптомы
Постоянный широкополосный шум на динамике, не зависящий от цифровой громкости,
режима class-H, mono/stereo, softclip. Клики убраны userspace-мьютом
(`tools/speaker-play.sh`). Шум остаётся и на цифровой тишине → источник в
аналоговом тракте после ЦАП.

### Ключевая находка
В Android `device/xiaomi/fog/init/init.target.rc` грузится модуль
`audio_fs1599`, `proprietary-files.txt` содержит `vendor/firmware/fs1599.fsm`.
FS1599 (FourSemi, i2c 0x34) — smart-boost, питающий PVDD усилителя AW87xxx
(см. комментарий в sm6225-xiaomi-fog.dts: «Smart-boost for the speaker
amplifier PVDD»). В mainline драйвера НЕТ — чип работает на OTP-дефолтах,
вся FSM-конфигурация Android не применяется.

### Разбор fs1599.fsm (416 байт, распарсен)
- preset_header: version 0x0100, customer "c3q", project "new",
  size 0x1a0, ndev=1; dev_list: bus 0, addr 0x34, npreset 0,
  reg_scenes 0x7.
- index[]: {off,type}: SPK_INFO@0x0c, REG_COMMON@0x30, REG_SCENES@0x5a
  (offsets от начала index, index начинается на 0x48 файла).
- REG_COMMON (10 записей):
  - 0x3e=0x8500, 0x3f=0x8110, 0x58=0x8250, 0x59=0x082c, 0x5a=0x00ac,
    0x5b=0x2000, 0x1f(ACCKEY)=0xca91, 0xd7=0x0410, 0x1f=0x0000,
    0xbc RMW pos15 len0 val 0x113e (clear bit15)
- REG_SCENES: scene 0x0001 (MUSIC, то что ставит mixer `FSM_Scene=0` → BIT(0)):
  0x21=0x0413, 0x22 RMW pos8 len2 val3, 0x23=0x0032, 0x18=0x000a,
  0x3e/0x3f/0xbc clear bit15, 0x1f=0xca91, 0x58=0x8250, 0x59=0x082c,
  0x19 RMW pos0 len4 val 0x000e, 0x5a=0x80ba, 0x5b=0x2004, 0x1f=0x0000.
  Также есть scene 0x0002 (VOICE) и 0x0004 (RING) — не нужны для теста.
- Формат reg_unit (u16 packed): bits[7:0]=addr, bits[11:8]=pos,
  bits[15:12]=len; pos==0&&len==15 → полная 16-бит запись, иначе RMW
  mask=((1<<(len+1))-1)<<pos. i2c-протокол fsm_reg_write: addr byte +
  u16 value (см. fsm_i2c.c).

### Последовательности из vendor fs1599.c
- i2c_reset: PWRCTRL(0xf010)=0x0002 → dummy read → PWRCTRL=0x0001,
  ждать CHIPINI(0xf00e)==0x0003|0x0300 (retry).
- reg_init: ACCKEY(0xf01f)=0x0091 → FSM_SCENE_COMMON → scene table →
  ACCKEY=0x0000.
- start_up: ACCKEY=0xCA91, ANACTRL(0xf0c0)=0x0010, PWRCTRL=0x0000,
  SYSCTRL(0xf011)=0x00C0, delay 10ms, ANACTRL=0x0000, ACCKEY=0x0000.
- shut_down: SYSCTRL=0x0000, delay 20ms, PWRCTRL=0x0001.
- REG(bf)=bf&0xFF → младший байт 16-битного "регистра" (старший байт —
  страница/банк, кодируется в addr? проверить fsm_i2c.c: вероятно
  16-бит адрес пишется как 2 байта).

### План
1. `fs1599-mini.c` по образцу aw87xxx-mini.c: i2c probe (chipid/CHIPINI),
   reset→common+MUSIC→start_up при включении, shut_down при выключении;
   sysfs mode/auto. DT-нода уже есть (compatible "foursemi,fs15xx" —
   либо оставить её и добавить алиас, либо сменить compatible).
2. `fastboot boot` → тест тишиной: если шум изменится/уйдёт — причина
   найдена; если нет — FS1599 не при чём, копать ACDB/кодек дальше.

### Fastboot-процедура (ВАЖНО — именно такой порядок)
```sh
fastboot reboot bootloader
fastboot --set-active=b
fastboot boot /mnt/128/Redmi10c-audio-re/rootfs/out/boot-linux.img
```
`fastboot boot` без reboot в bootloader давал `Load Error` (transient).
`set-active=b` обязателен — Ubuntu на слоте B (cust-раздел). Android на A.
НИКОГДА не `fastboot flash` — только `fastboot boot`.

## 12. FS1599-mini: реализация и результат первого теста (2026-11-20)

### Реализовано
- `drivers/misc/fs1599-mini.c` + Kconfig/Makefile/`CONFIG_FS1599_MINI=y`.
  probe: i2c_reset → ACCKEY 0x0091 → REG_COMMON → MUSIC scene → lock.
  sysfs `power` = on/off (vendor start_up/shut_down).
- `tools/speaker-play.sh`: boost on перед PA music, off после PA off.
- Коммит `9088c62`, образ `rootfs/out/boot-linux.img`.

### Результат на железе
- Драйвер привязался: `/sys/bus/i2c/devices/2-0034` (modalias
  `foursemi,fs15xx`), `/sys/bus/i2c/drivers/fs1599-mini/` есть.
- **Все i2c-транзакции NAK: -6 (ENXIO)** — чип не отвечает электрически.
  Проверено сырым i2c-rw: scan bus2 даёт ACK только на 0x3e, 0x55, 0x58
  (lcm-bias?, sh366101, aw87xxx). 0x34 мёртв.
- NAK и при: PA mode=music; активном аудио-пути (aplay silence,
  AUX_RDAC on, codec supplies up).

### Анализ питания FS1599 (vendor fsm_i2c.c)
- `fsm_i2c_probe`: `fsm_vddd_on()` → `regulator_get(dev,"fsm_vddd")`,
  set 1.8V, enable. **В DT нет `fsm_vddd-supply`** → на Android тоже
  уходит в "error getting fsm_vddd regulator" и продолжает — т.е.
  VDDD либо always-on, либо этот путь не используется.
- `fsm_ext_reset`: только если есть `fsm,rst-gpio` — в DT нет.
- `fsm_probe`: читает DEVID reg 0x01 → при NAK probe фейлится.
  Значит на Android либо чип отвечает, либо audio_fs1599 тоже падает
  и FS1599 не используется (PA работает и без него — наш звук есть).
- `fsm_speaker_onn/off` вызывается из wcd937x DAPM-виджета
  `fs1599_dev_0_pa_event` (POST_PMU/PRE_PMD) — буст включается вместе
  с аудио-трактом.

### Гипотезы почему NAK
1. **VDDD/AVDD чипа запитан от rail, который поднимается только в
   определённом состоянии** (например от PA_VDD или codec supply,
   который мы не воспроизвели). Проверить на Android: `dmesg | grep fsm`
   и i2c ACK на 0x34 в покое и при playback.
2. **Чип не распаян на данной ревизии** (fog/rain PCB могут отличаться;
   dtsi общий). Если на Android audio_fs1599 probe тоже фейлится —
   FS1599 отсутствует и гипотеза снимается.
3. Нужен полный vendor-подобный power sequence до i2c (маловероятно —
   i2c сам по себе не требует(boost off)).

### Следующие шаги (когда телефон вернётся)
- Загрузить Android (slot A), root: `dmesg | grep -i "fsm\|fs1599"`,
  `lsmod | grep fs1599`, i2c scan 0x34 в покое и во время playback.
- Если на Android чип мёртв — FS1599 ни при чём, искать дальше
  (ACDB/кодек/PA-профиль).
- Если на Android жив — выяснить, что его будит (вероятно VDDD от
  регулятора, включаемого audio-машиной или codec driver).

## 13. Статический анализ после FS1599 (2026-11-20, телефон offline)

### FS1599 — гипотеза, скорее всего, мертва
- Повторное подтверждение: probe bind'ится (`2-0034`), все транзакции
  NAK (-6). Сырой i2c-rw scan bus2: ACK только на 0x3e/0x55/0x58.
- В `recon/prev-audio/SPEAKERS.md` уже зафиксировано: «чип не
  распаян/не отвечает, в Linux драйвер не нужен» — NAK воспроизводится
  и при активном тракте (PA music + aplay silence).
- Vendor probe (`fsm_i2c.c`) делает `fsm_vddd_on()` →
  `regulator_get("fsm_vddd")` — в DT supply нет, на Android тоже
  ошибка и probe продолжается; `fsm,rst-gpio` отсутствует.
- **Решающий тест на Android (slot A, root)**: `dmesg | grep -i fsm`,
  `i2cdetect`/`i2cget` на 0x34 в покое и во время speaker playback.
  Если и там NAK — FS1599 закрываем окончательно.

### Найден реальный регистровый diff: PDM_WD_CTL2
- `wcd937x_codec_enable_aux_pa`, PRE_PMU:
  - vendor: `PDM_WD_CTL2 = 0x05` (EN | HOLD_OFF, **TIMEOUT_SEL=0**)
  - mainline: `0x07` (EN | TIMEOUT_SEL | HOLD_OFF)
- Watchdog-IRQ handler в mainline — заглушка (`IRQ_HANDLED`), так что
  IRQ сам по себе не мьютит, но TIMEOUT_SEL меняет поведение
  PDM-watchdog'а AUX-тракта. Дёшево проверить: писать 0x05 как vendor.

### Проверено и совпадает с vendor (diff чистый)
- `rx_macro_enable_interp_clk` (ON/OFF): PGA mute, DSM clk, CFG2 HPF
  cut freq, compander coeff, hd2, hphdelay, softclip, aux_hpf,
  classh — всё на месте; `idle_detect_control` у vendor рано выходит
  (hph_idle_detect_en=0 default) — не diff.
- `rx_macro_enable_vbat` («RX INT2_1 VBAT») в mainline **отсутствует
  вообще** — но это VBAT/BCL speaker-protection для INT2 SEC MIX,
  спикер-путь его не использует; на Android `RX AUX VBAT Enable=0`.
  Не причина.
- Codec AUX-цепочка: IN3_AUX←VDD_BUCK/CLS_H_PORT→RX3→RDAC4→AUX_RDAC→
  AUX PGA→AUX — идентична; `enable_aux_pa` в mainline — надмножество
  vendor (добавляет RX_SUPPLIES bit6/7 — upstream-фикс, ок).
- AUX analog-регистры (`AUX_SW_CTL`, `PA_AUX_IN_CONN`, `BIAS_AUX_*`)
  никем не пишутся ни в vendor, ни в mainline — живут на дефолтах.
- Codec reg_defaults diff — только EAR/MBHC, к AUX не относится.

### aw87xxx / ACF
- Vendor грузит `aw87xxx_acf.bin` (парсится `aw_acf_bin.c`):
  data_type REG (профильные регистры) + AW_MONITOR (speaker-monitor
  для защиты). Финальные регистры нашего `music`-профиля совпадают
  с Android-dump'ом — monitor/DSP (`aw_dsp.c`, `aw_send_afe_cal_apr`)
  это VMAX/protection через ADSP, не влияет на шумовой порог.
- Открыто: убедиться, что ACF "Music" профиль не содержит регистров
  помимо снятой таблицы (можно распарсить acf оффлайн).

### ACDB — переоценка
- DSP-обработка (гейт/лимитер) в ADSP **не может** убрать шум,
  находящийся после ЦАП (аналоговый тракт кодека→PA) — на цифровой
  тишине он всё равно был бы слышен. Остаётся вариант, что ACDB пишет
  **регистры кодека напрямую** (device params) — проверяется только
  полным дампом регистров.

### План при следующем включении телефона
1. На Linux: дамп `/sys/kernel/debug/regmap/*/registers` кодека и
   rx-macro во время silence-playback (regmap debugfs включён).
2. На Android (slot A, root): то же через vendor regmap debugfs,
   playback → diff регистров → точный список отличий.
3. A/B `AUX PATH Mode` NORMAL_MODE vs HP_MODE на silence (дешёвый тест,
   раньше не прогонялся чисто).
4. Патч PDM_WD_CTL2 0x07→0x05 (vendor-parity) — одной строкой.
5. Если diff пуст — остаются: шумовой порог самого тракта (HW),
   либо скрытая разница в питании PA (measure-only).

## 14. ACF-разбор aw87xxx_acf.bin + rx-macro defaults diff (2026-11-20)

### aw87xxx_acf.bin (1374 B, 7 DDE-записей по 0x40)
- Формат: заголовок ACF → DDE v1.0.0.0 (type=2, dev_name="aw87390",
  data_type ~0x0004_XXXX, data_offset/data_size) → блоки с bin-header
  (`aw_data_with_header`, 60 B) + reg-пары (1B addr + 1B val).
- Блок @0x290 = music-профиль: `67 23 | 02 07/00/1c | 03 08 | 04 05 |
  05 0a | 06 0e | 07 4e | 08 09 | 09 08 | 0a 4b | 61 b3 | 62 24 |
  63 09 | 64 24 | 65 15 | 79 7a 7a 6c 78 80 | 66 30 | 78 00 |
  68 1b | 69 5b | 70 1c | 71 00 | 72 fe | 73 4f | 74 24 | 75 02 |
  01 07`.
- Отличия от нашей `aw87xx_prof_music`: ACF пишет `66 30`, `78 00`,
  без `76/77`, без `59 4a`/`60 ca`, `66` не `10`. Наша таблица
  извлечена из **живого Android-дампа** (включая runtime-правки
  поверх профиля) — dump верифицирован, ему доверяем больше.
- Открыто: имеет ли смысл A/B подменить music-профиль чистым
  ACF-вариантом (66 30/78 00, без 76/77/59/60) — дёшево через sysfs,
  если захочется исключить PA-конфиг.

### rx-macro reg_defaults: vendor vs mainline — ПОЧТИ ИДЕНТИЧНЫ
Скрипт-сравнение `bolero_defaults` (vendor, RX-окно 0x1000+) vs
`rx_defaults`+`rx_2_5/pre_2_5` (mainline):
- 239 общих регистров, **1 отличие**: `0x02A0` (BCL_VBAT_RF_PROC1)
  vendor=0x00, mainline=0x2a — VBAT/BCL, не используется.
- 46 регистров есть только в mainline-таблицах (RXn-path per-channel
  defaults — у vendor они в другом виде/не в этой таблице).
- Вывод: дефолтное состояние rx-macro совпадает; разница не в defaults.

### Сводка статически исключённого
codec+macro defaults ≈ идентичны; event-handlers ≈ идентичны
(DLY_Z пофикшен); aux_pa/enable_aux_pa — mainline надмножество;
io_init идентичен; class-H режимы A/B не влияют; softclip/HPF/mono/
stereo/громкость не влияют; FS1599 мёртв на обоих; VBAT не нужен;
ACDB DSP не может убрать post-DAC шум.

### Осталось проверить на железе
1. `AUX PATH Mode` NORMAL_MODE vs HP_MODE на silence (не прогонялось).
2. PDM_WD_CTL2 0x07→0x05 (vendor parity, 1 строка).
3. Описание характера шума от пользователя (hiss/hum/crackle?) —
   снимет половину гипотез.
4. Linux regmap-dump кодека+macro во время playback → сравнить
   с vendor-ожиданиями; Android-дамп недоступен без root.
5. Тест «шум есть при PA on без аудио-тракта?» — локализует
   codec-vs-PA.

## 11. РЕШЕНО: белый шум = DC_COEFF_SEL не выставлялся для AUX (2026-11-22)

### Корневая причина
Vendor `lpass-cdc-rx-macro.c::droop_setting()` пишет `RX_PATH_CFG3`
(DC_COEFF_SEL, биты 0-1) для **всех** интерполяторов включая AUX/RX2:
rate<6→0x03, <8→0x01, <0xB→0x02, иначе 0x00 (на 48 кГц → 0x03).

В mainline та же логика живёт в `rx_macro_config_compander()`, но стоит
`if (comp == INTERP_AUX) return 0;` **до** записи → AUX навсегда оставался
на probe-default `0x02` вместо `0x03`. Неверный набор DC-коэффициентов
интерполятора = постоянный белый шум на аналоговом выходе AUX, не
зависящий от цифровой громкости/сигнала. Подтверждено живым чтением
regmap: `0x0510 (RX2_PATH_CFG3) = 0x02` до фикса, `0x03` после.

### Фикс (kernel.patch, коммит 478df06)
Early-return `INTERP_AUX` в `rx_macro_config_compander()` перенесён
НИЖЕ записи DC_COEFF_SEL — AUX получает тот же выбор коэффициентов,
что и vendor; compander-часть для AUX по-прежнему пропускается.

### Проверено на железе (fastboot boot, временно)
- Тишина 10с: шум отсутствует (раньше — постоянный «ш-ш-ш» с задержкой ~2с).
- Тон 440 Гц: слышен, чистый.
- `speaker-play.sh` с ПРАВИЛЬНЫМ LEN=длительность файла: ноль щелчков.
  ВАЖНО: LEN должен совпадать с реальной длиной WAV — при LEN>файла
  aplay завершается раньше PA-off → щелчок на power-down кодека.
- PA-профиль/AGC/гейн, AUX_AUXPA bit4, PDM watchdog — все исключены
  как причины (проверены A/B, шум не зависел).

### Цепочка поиска (для истории)
PA regmap Android==Linux; микшеры Android==Linux; regulator'ы 1.8V==1.8V;
codec init_reg идентичен vendor; class-H aux state идентичен;
watchdog off — мимо; AUX_AUXPA bit4=0 — мимо; PA factory-default — мимо;
RX-macro mixer parity — мимо; → vendor vs mainline driver diff →
droop_setting vs config_compander early-return.

### Кандидат на upstream
Баг воспроизводим на любом mainline с AUX/LO-выходом wcd937x+
lpass-rx-macro — стоит отправить патч в ALSA. Файл:
sound/soc/codecs/lpass-rx-macro.c, функция rx_macro_config_compander().

## 12. Микрофон — подтверждён рабочим (2026-11-22)

Запись AMIC1→ADC1→TX работает: `tools/mic-capture.sh` (адаптирован из
старого дерева). Проверено на железе — разборчивая речь, без клиппинга
при vendor `ADC1 Volume=8`.

Грабли:
- **`arecord -D default` пишет тишину**: на Ubuntu rootfs 'default'
  резолвится через PulseAudio-плагин → источник Pulse = молчание,
  кодек не открывается вообще (pcm status "closed", WAV из нулей).
  Только `hw:0,0`.
- `hw:CARD=...,DEV=0` может давать EINVAL в зависимости от состояния —
  `hw:0,0` надёжнее.
- `MultiMedia1 Mixer TX_CODEC_DMA_TX_3` (numid=783) должен быть on.
- Vendor `ADC1 Volume=8` (~2дБ); 20 = +5dБ → клиппинг на громкой речи.
  Android добирает уровень DSP/AGC — raw-путь тише, но чистый.
- Муксы не персистентны между ребутами — скрипт ставит их каждый раз.

## 12. Earpiece (handset) — РАБОТАЕТ (2026-11-23)

Разговорный динамик заведён через второй DAI-link
`RX_CODEC_DMA_RX_0 → RX macro AIF1_PB → SWR → WCD937x → EAR`
(`wcd-earpiece-dai-link` в DT, коммит `aeb1924`).

### Ключевая находка

Тишина при живом тракте была из-за **`HPHL Switch`** — единственный
контрол, который вызывает `wcd937x_connect_port()`: без него SWR-порт
кодека (HPH_L channel) не подключается к master channel map, и
`sdw_stream_add_slave()` на hw_params собирает поток без этого канала.
Симптом: DAPM всё On, BE RUNNING, щелчки включения аналогового тракта —
но данных нет. `HPHL Switch` обязан быть выставлен **до** старта
потока (port_config читается в hw_params; установка после старта даёт
EIO). Аналог speaker-пути — `LO Switch`.

### Vendor handset-маршрут (Android tinymix/tinyplay — проверен, тон был)

`RX_CODEC_DMA_RX_0 Audio Mixer MultiMedia1=1`, `RX_MACRO RX0 MUX=AIF1_PB`,
`RX INT0_1 MIX1 INP0=RX0`, `RX INT0_1 INTERP=RX INT0_1 MIX1`,
`RX INT0 DEM MUX=CLSH_DSM_OUT`, `RX_EAR Mode=ON`, `RX HPH Mode=CLS_H_ULP`,
`RX_RX0 Digital/Mix Volume=84` (0 dB), `HPHL Switch=on`,
`EAR_RDAC=on`, `RDAC3_MUX=RX1`, `EAR PA GAIN=G_6_DB`.

### Отличия/грабли mainline

- `RX HPH Mode` enum в mainline перемешан: строка `CLS_H_LOHIFI` =
  vendor `CLS_H_ULP` (class-H режим питания EAR-каскада).
- `HPHL_COMP`/`HPHR_COMP Switch` должны быть **off** (на Android Off;
  включённые compander'ы добавляли белый шум).
- Linux `EAR_PA Volume` 0..16: 0 = +6 dB = vendor G_6_DB.
- DAPM при закрытии потока сам гасит весь тракт; ручное выключение
  аналоговых ключей ПОСЛЕ close даёт pop.

### Click-free shutdown

Порядок в `tools/earpiece-play.sh`: digital mute → через ~1 с выключить
`RX_EAR Mode`/`EAR_RDAC`/`HPHL` при ОТКРЫТОМ потоке (graceful PMD с
class-H discharge) → закрытие потока ~через 2 с. Остаточный очень тихий
щелчок на power-down был устранён 2026-11-27 в ядре
(`ignore_pmdown_time` + vendor cross-call RX mute) — см. раздел 15.
Скрипт остаётся для клик-фри тестового тона, но обычный `aplay` через
UCM-профиль теперь тоже чист.

### Проверено

- Тон в разговорном динамике — есть (Android-маршрут воспроизведён 1:1).
- Цифровая тишина на max gain: faint hiss как у speaker-пути (паритет
  с Android), compander'ы off → шум минимален.
- Микрофон и speaker-путь не пострадали.

## 13. Earpiece shutdown — vendor sequence vs mainline (анализ CAF, 2026-11-23)

Источники: `recon/caf-src/wcd937x-caf.c` (sm6225 motregen),
`recon/caf-src/rx-macro.c`, `recon/caf-src/internal.h`.
Android debugfs недоступен (нет DEBUG_FS) — анализ по коду.

### Vendor POST_PMD для EAR PGA (enable_ear_pa) — ПОЛНАЯ последовательность

```
comp_ctl 0x80 -> 0            (если comp1 off)
usleep 7ms
clsh FSM: POST_PA / STATE_EAR
FLYBACK_EN bit2 -> 1
PDM_WD_CTL2 (AUX) или PDM_WD_CTL0 -> 0     (mask 0x05 / 0x17!)
clear WCD_EAR_EN
usleep 10ms
EAR_EAR_EN_REG bit1 -> 0      /* disable EAR CnP FSM */
ANA_EAR bit7 -> 1             /* toggle EAR PA: on  */
ANA_EAR bit7 -> 0             /* toggle EAR PA: off —
                                "let PA control registers take effect" */
EAR_EAR_EN_REG bit1 -> 1      /* re-enable CnP FSM */
```

Mainline `wcd937x_codec_enable_ear_pa` POST_PMD обрывается после
`PDM_WD_CTL0 -> 0` — **отсутствует весь хвост**: 10ms sleep, CnP FSM
gating (`EAR_EAR_EN_REG` bit1) и toggle `ANA_EAR` bit7. Это и есть
vendor anti-pop последовательность для EAR power-down.

### Прочие расхождения vendor vs mainline (EAR/HPHL путь)

| Место | CAF vendor | Mainline |
|---|---|---|
| `PDM_WD_CTL0` (HPHL/EAR path) | mask `0x17`, val `0x13` (биты 0,1,4) | mask `0x07`, val `0x03` (биты 0,1) — **bit4 не ставится** |
| RX_MUTE вокруг codec PMD | `update_wcd_event(RX_MUTE)` → rx-macro `PGA_MUTE` (bit4 `RX_PATH_CTL`+`MIX_CTL`) на RX0; mute в PRE_PMD, unmute в POST_PMU; пропускается если активен HPHL | нет cross-call; аналог — `snd_soc_dai_digital_mute()` на stream stop (до `dapm_stream_stop`) |
| `swr_slvdev_datapath_control()` | true в PRE_PMU, false на PMD | нет (видимо покрыто sdw stream lifecycle) |
| `WCD_EAR_EN`/`WCD_HPHL_EN` status bits | есть, управляют skip-логикой | есть (`status_mask`) |
| `RX_EAR Mode` | rx-macro флаг `is_ear_mode_on` → class-H coeffs (CLSH_HPH_V_PA 0x39 vs 0x1C) | то же (`RX_EAR Mode Switch`) — только конфиг, не power |
| HPHL PA POST_PMD | + `HPH_TIMER1` bit1, mbhc notifiers, `ANA_HPH` bit5, PDM_WD_CTL0 clear | почти то же |

### Вывод по щелчку

Ручное выключение `RX_EAR/EAR_RDAC/HPHL` из userspace запускает codec
widget PMD **вне stream-контекста** — rx-macro RX0 в этот момент ещё
немьючен (PGA_MUTE снимается только на stream stop) → живой сигнал в
умирающий аналоговый каскад = pop. Vendor никогда не дёргает эти
ключи руками — codec PMD идёт только через stream stop, где
`digital_mute(1)` уже выставил PGA_MUTE.

### План тестов на Linux

- **T1 — natural close**: убрать ВСЕ ручные выключения codec-ключей;
  только volume-mute хвост + закрытие потока; teardown ограничить
  `RX_CODEC_DMA_RX_0 mixer=0` + цифровые rx-macro resets. Если чисто —
  vendor-поведение достигнуто без патчей.
- **T2 — kernel patch** (если T1 кликает): портировать vendor-хвост
  POST_PMD в `wcd937x_codec_enable_ear_pa` (10ms → CnP FSM off →
  ANA_EAR bit7 toggle → CnP FSM on) + `PDM_WD_CTL0` parity
  (mask 0x17 val 0x13 вместо 0x07/0x03). Сборка → `fastboot boot`.
- **T3 — диагностика**: при необходимости включить
  `REGMAP_ALLOW_WRITE_DEBUGFS` или добавить pr_debug для сравнения
  порядка записей регистров.
- Регрессия: speaker (`speaker-play.sh`) и mic (`mic-capture.sh`).

### Результат тестов (2026-11-23, kernel bc53008 + scripts)

- **T1 natural close** (без ручных codec-off): тройной щелчок — mass PMD
  всех виджетов за раз всё ещё попит.
- **EAR_RDAC-off mid-stream**: mute → 1с → `EAR_RDAC Switch off` →
  закрытие — **чисто, без щелчков** (2 прогона). Кодек гаснет через
  vendor POST_PMD-последовательность из kernel-патча; stream abort
  (EIO) безвреден — всё уже замьючено/погашено.
- `HPHL Switch` mid-stream НЕ трогать — это SWR port_config bookkeeping,
  флип убивает running stream (EIO).
- `RX_EAR Mode Switch` — rx-macro флаг class-H coeffs, не power; в
  shutdown не нужен.
- Speaker regression: OK (route + speaker-play.sh, exit 0).

### Финал (2026-11-23)

Рабочая click-free последовательность — **быстрый teardown всех ключей
сразу после digital mute** (~0.1 c между выключениями, поток открыт):
`EAR_RDAC off` → `HPHL Switch off` → `RX0 MUX/INT0/DEM ZERO` → закрытие.
Разнесённые во времени выключения (>1 c) дают щелчок — видимо,
частично погашенный тракт с живым rx-macro выходом ловит pop на
последующих PMD. Медленный вариант с одним EAR_RDAC-off тоже чист,
но только если rx-macro роутинг гасится до закрытия.

### Статус: FROZEN (2026-11-23)

Earpiece считается завершённым и зафиксированным:

- Звук + тишина на max gain подтверждены пользователем («идеален»).
- `tools/earpiece-play.sh` — единственная точка входа; kernel.patch
  содержит DT-линк, enum-fix и vendor POST_PMD-хвост.
- 2026-11-27: остаточный клик при закрытии потока устранён в ядре
  (`ignore_pmdown_time` + vendor cross-call RX mute); UCM2-профили
  `Earpiece`/`Mic`/`VoiceCall` добавлены. См. раздел 15.
- Дальнейшие правки earpiece-тракта не планируются; при возврате —
  сначала этот раздел.

### Speaker-шум после earpiece-работ (2026-11-23, расследование)

Симптом: пользователь сообщил о «шуме и щелчках» на обычном динамике.
A/B на двух ядрах:

- `backups/2026-11-22-dc-coeff-fix/boot-linux-dc-coeff.img` (до
  earpiece-работ) — **тот же шум** → НЕ регрессия kernel.patch.
- Полный mixer-reset всех выходов не убирает шум.
- `FS1599` по-прежнему NAK (-6), boost не влияет.
- PulseAudio живёт только с `auto_null` sink — карту не трогает.
- `RX2 PATH_CFG3=0x03` (DC_COEFF_SEL fix) на месте и верен для 48 кГц.

Гипотезы: (1) тот же faint analog hiss, что подтверждён как
Android-parity 22.11 — мог стать заметнее на фоне тихого earpiece;
(2) щелчки PA-профиля `music->off` при ручных последовательностях;
(3) остаточное состояние кодека/AW87xxx через тёплые ребуты —
проверить холодной загрузкой. Отдельно: 23.11 ядро упало в
`ext4_htree_store_dirent` (UFS/ext4, известная проблема, не audio).

## 15. Earpiece click — root cause и kernel fix (2026-11-27)

Клик при закрытии потока был не в userspace и не в маршруте: вендорное
ядро Android на том же handset-маршруте и том же `tinyplay` играет
чисто, без клика. Причины в mainline — две:

1. **Отложенный DAPM power-down.** ASoC по умолчанию ставит
   `pmdown_time` (5 с) и гасит тракт не при закрытии PCM, а в
   delayed work. Аналоговый EAR гаснет позже (на слух — через 1–2 с),
   когда rx-macro уже никто не мьютит → pop. Фикс: `sm8250.c` ставит
   `ignore_pmdown_time` для FE-линков, DAPM останавливается сразу.
2. **Нет vendor cross-call RX mute.** Вендор в
   `wcd937x_codec_enable_ear_pa` на `PRE_PMD` сначала мьютит rx-macro
   RX0 (`PGA_MUTE`), и только потом гасит аналоговый EAR. В mainline
   этого не было; codec-DAI глох раньше rx-macro. Фикс:
   `lpass_rx_macro_mute_path()` (экспорт из `lpass-rx-macro.c`) +
   вызов из `wcd937x` на `PRE_PMD` (mute) и `POST_PMU` (unmute).

Проверено: UCM2-профиль `Earpiece` + обычный
`aplay -D hw:0,0` — чисто, без клика, после свежей загрузки.
`pmdown_time` в sysfs может показывать 5000 (это само поле), но
`ignore_pmdown_time` отключает delayed work. Микрофон не пострадал
(3 с, RMS ~70, 97 % ненулевых). Регрессия speaker — отдельная задача,
проверять после разрешения (пункт 3).

### Использование UCM2

На устройстве нужен пакет `alsa-ucm-conf`; конфиги лежат в
`rootfs-overlay/usr/share/alsa/ucm2/conf.d/qcm6490/` и ставятся в
`/usr/share/alsa/ucm2/conf.d/qcm6490/`. Карта открывается по `hw:0`
(по имени `XiaomiRedmi10C` `alsaucm` не находит конфиг).

```
alsaucm -c hw:0 set _verb Earpiece
alsaucm -c hw:0 set _enadev Earpiece
aplay -D hw:0,0 -c1 -r48000 /data/local/tmp/tone.wav
alsaucm -c hw:0 set _disdev Earpiece

alsaucm -c hw:0 set _verb Mic
alsaucm -c hw:0 set _enadev Mic
arecord -D hw:0,0 -c1 -r48000 -f S16_LE -d 5 /data/local/tmp/mic.wav
```

`VoiceCall`: `_verb VoiceCall`, затем `_enadev Earpiece` и `_enadev Mic`.

## 16. Основной динамик — A/B с Android (2026-11-27, в работе)

Эталон (Android, вендорный `speaker`-путь, `tinymix`/`tinyplay`):
тишина 6 с на полной громкости — реального шума нет, только базовый
очень тихий фон (слышен только слухом автора).

Mainline (тот же набор + `LO Switch=on`, `RX HPH Mode`, PA `music`):
- тон проходит только с `LO Switch=on` (без него тишина, тон не слышен);
- шум полноценный и **не зависит от цифровой громкости** → источник
  после DSP-громкости (AUX/class-H/LO/PA);
- `RX HPH Mode`: UI-метки сдвинуты относительно `wcd_clsh_mode`
  (`0=CLS_H_NORMAL 1=HIFI 2=LP 3=CLS_AB 4=LOHIFI 5=ULP 6=AB_HIFI 7=AB_LP
  8=AB_LOHIFI`); значение 4 (LOHIFI) шум не уменьшило;
- `speaker-play.sh`: маршрут теперь ставится заново перед каждым
  прогоном (после закрытия PCM DAPM сносит route → EINVAL/EIO);
- `ignore_pmdown_time` и cross-call не являются причиной шума
  (клик ушёл, шум остался).

Следующий шаг: снять regmap-дамп AUX/LO/class-H/PA в Android во время
тишины и сравнить с mainline построчно.

## 17. Основной динамик — РЕШЕНО (2026-11-28)

Симптом: реальный шум на speaker, не зависит от цифровой громкости.

**PA-only тест:** `echo music` в PA **без PCM-потока**, кодек
(AUX/LO/EAR) выключен — идеальная тишина. Значит PA сам по себе чист,
а шумит аналоговый выход кодека AUX, который PA усиливает.

**Корневая причина:** mainline `wcd937x_codec_aux_dac_event()` в
`PRE_PMU` включал `WCD937X_AUX_AUXPA BIT(4)` (и выключал в
`POST_PMD`) **вдобавок** к `AUX PATH Mode=HP_MODE`, который уже
ставит этот бит (`wcd937x_aux_path_mode_put()`). Vendor CAF
`wcd937x_codec_aux_dac_event()` этого не делает — бит4 ставится
только через `AUX PATH Mode`. Лишний toggle PA-клока в DAC-событии
оставлял аналоговый AUX-тракт в шумном состоянии.

**Фикс:** убраны `AUX_AUXPA BIT(4)` set/clear из `aux_dac_event`
(vendor parity). В этой же сборке:
- vendor RX3 mute/unmute cross-call в `enable_aux_pa` (как RX0 для
  earpiece);
- `ANA_RX_SUPPLIES` биты 6/7 не ставятся (vendor CAF их не ставит);
- `0x0510=0x03` на 48 кГц сохранён;
- `speaker-play.sh` ставит `LO Switch=on` и `RX HPH Mode=CLS_H_LOHIFI`
  (реальный ULP) и переприменяет маршрут перед каждым прогоном.

**Проверено:** тишина — абсолютная; тон 1 кГц на VOL=70 (−14 дБ) и
VOL=44 (~10%) — чисто, без шума и щелчков. ACDB/ASM topology/PA
VMAX/48k DC-коэф — не причина (проверены A/B).

**Регрессия (2026-11-28):** на #20 после speaker-фикса проверены
earpiece-тон и переключение earpiece→speaker — оба чистые, без
щелчков/шума; mic-путь не затрагивался.

## 18. PA (AW87xxx) — тайминг перенесён в ядро (2026-11-28)

Раньше PA включался/выключался из `speaker-play.sh` по таймингу.
Теперь это делает ядро:

- `lpass-rx-macro.c`: на `mute_stream` для AIF2 (speaker) вызывается
  колбэк PA:
  - `mute=1` → PA `off`, затем `msleep(500)` **до** DAPM power-down
    кодека (клик-фри shutdown);
  - `mute=0` → PA `music` (после поднятия AUX-тракта).
- `aw87xxx-mini.c`: регистрирует колбэк через
  `lpass_rx_macro_register_pa_cb()`, применяет профиль `music`/`off`;
  добавлен мьютекс на profile apply.
- UCM2: добавлен профиль `HiFi` с устройством `Speaker`
  (маршрут RX1/AUX/LO, ULP, громкость 70). PA в UCM не трогается —
  его ведёт ядро.

Использование без скрипта — через `rain-ucm` (обёртка над `alsaucm -b -`):

```
rain-ucm speaker on
aplay -D hw:0,0 -c2 -r48000 tone.wav
rain-ucm speaker off

rain-ucm earpiece on / off
rain-ucm mic on / off
rain-ucm voicecall on / off
```

Важно: в `alsaucm 1.2.15.2` **non-interactive** форма
`alsaucm -c hw:0 set _verb ... / set _enadev ...` падает с
`No such file or directory`, хотя конфиг валиден. Batch-режим
`alsaucm -b -` и интерактивный `-i` работают; поэтому добавлен
`/usr/local/bin/rain-ucm`.

`_disdev/_enadev` перед повторным запуском нужен потому, что DAPM
сносит микшерный маршрут при закрытии PCM; UCM-aware плеер делает
это сам. `tools/speaker-play.sh` теперь опционален (дефолт
`KERNEL_PA=1`, PA не трогает) и остаётся удобной тестовой утилитой.

Проверено: тишина и тон через `alsaucm + aplay` — чисто, без шума и
щелчков; в `dmesg` PA `profile 'music' applied` → `'off' applied`.
Earpiece/mic не затронуты.
