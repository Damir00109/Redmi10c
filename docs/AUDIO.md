# AUDIO.md — задание: поднять звук с нуля

Ты — агент, который **ничего не знает про аудио** на этом устройстве.
Вся предыдущая аудио-разработка стёрта из этого дерева намеренно.
Твоя задача — самостоятельно довести аудио до рабочего состояния.

## Устройство

Xiaomi Redmi 10C (`fog`/`rain`), Qualcomm SM6225 «Khaje», mainline Linux 7.3
(ветка `v7.3.0`, kernel 7.3.0-dirty). Android (LineageOS/AOSP, kernel 4.19)
живёт на слоте A и является эталоном «как должно звучать».

## Текущее состояние

- **Микрофон AMIC1 (захват) работает** — capture-путь проверен, чистая запись.
- **Воспроизведение не работает / не настроено** — звук надо поднимать
  самостоятельно: маршрут, микшеры, клоки, SoundWire, кодек, class-H, PA.
- Ядро собрано с `CONFIG_SND=y`; аудио-драйверы mainline на месте:
  `sound/soc/codecs/wcd937x*.c`, `lpass-{rx,tx,va}-macro.c`, `wcd-clsh-v2.c`,
  `drivers/soundwire/qcom.c`, `sound/soc/qcom/qdsp6/`.
- Аппаратная начинка: аудиокодек Qualcomm WCD937x по SoundWire (2 слейва:
  RX-мастер `a610000`, VA/TX-мастер `a740000`), LPASS RX/TX/VA макросы,
  аудио-DSP (ADSP, q6afe/q6asm через APR), внешний PA Awinic aw87xxx
  (динамик), FSA4480 (коммутация гарнитуры/динамика), MBHC (кнопки гарнитуры).

## Эталонные исходники (читать в первую очередь)

Вендорные аудио-драйверы Android 4.19 — «более открытый» код, чем стоковые
CAF-блобы. Локальный архив (НЕ в этом репо):

- `/mnt/931/LIneageOS/kernel_sm6225/techpack/audio/` — всё аудио ядра:
  - `asoc/codecs/wcd937x/` — кодек (wcd937x.c, regmap, tables, mbhc, slave)
  - `asoc/codecs/bolero/rx-macro.c`, `tx-macro.c`, `va-macro.c` — LPASS-макросы
  - `asoc/codecs/wcd-clsh.c`, `wcd9xxx-common-v2.c` — class-H усилитель
  - `asoc/bengal.c` — машинный драйвер (DAI-линки, mixer-роутинг)
  - `soc/soundwire.c`, `swr-mstr-ctrl.c`, `swr-wcd-ctrl.c`, `regmap-swr.c`
- `/mnt/931/LIneageOS/kernel_sm6225/drivers/soundwire/` — SWR-стек вендора
- `/mnt/931/LIneageOS/kernel_sm6225/arch/arm64/boot/dts/vendor/qcom/`
  `bengal-audio-overlay.dtsi` — **вендорный DT**: SWR port/channel mapping,
  клоки, power domains, все `qcom,*` свойства аудио
- `/mnt/931/LIneageOS/los24/` — Android-сторона: `configs/audio/`
  (mixer_paths.xml, audio_policy, audio_platform_info для fog),
  `vendor/xiaomi/fog/proprietary/` (HAL, ACDB, libacdbloader, adsprpc)
- Стоковый DTB устройства: `/mnt/128/fdt-stock-fog.dtb` (+ `.dts`)

## ЖЕЛЕЗНЫЕ ПРАВИЛА (нарушать нельзя)

1. **Эксперименты — ТОЛЬКО `fastboot boot <образ>`**, НИКОГДА `fastboot flash`.
   Образ, загруженный один раз, не остаётся в телефоне. Прошитый битый
   boot-образ = постоянный бутлуп, который чинится только руками в fastboot.
2. **Слоты.** Linux — только слот B. Android — слот A, его не трогать:
   это откат и эталон. Активный слот переключается `fastboot set_active`.
3. **Правильная последовательность загрузки (точно, в этом порядке):**
   ```
   adb reboot bootloader        # или reboot bootloader из Ubuntu
   fastboot set_active b
   fastboot boot <образ>
   ```
   Если ты в fastboot и видишь Android-сообщения — ты в слоте A, Linux там
   нет и не будет. `fastboot reboot` без `set_active b` грузит активный слот.
4. **Если образ не грузится** — телефон сам возвращается в fastboot
   (это нормально, Android на A цел). Не паникуй: `set_active b` +
   `fastboot boot` снова. Для отладки ядра есть rescue-образ
   (`out/boot-display-console-rescue.img`), консоль — USB ACM `/dev/ttyACM0`
   (на хосте; иногда нужен Ctrl-C для prompt). adb может уходить в
   `offline` — `adb kill-server && adb start-server` или переподключение
   кабеля; `/dev/ttyACM0` при этом часто продолжает работать.
5. **Android root есть** (`su` через Magisk), `adb` на хосте работает и в
   Android, и в Ubuntu.

## Тестовые сигналы — ТОЛЬКО синтетические

Пользователь разрешил тесты ТОЛЬКО с файлами, которые ты сгенерируешь сам:

- **Тишина** (нули) — проверка шумового порога тракта
- **Синусоида** (напр. 440 Гц / 1 кГц, 48 кГц, стерео) — проверка канала,
  частотной характеристики, искажений
- **Никакой музыки, никаких реальных записей голоса** — пользователь
  просил не воспроизводить аудио-контент. Всегда говори пользователю,
  что сейчас играет и в каком ухе/канале слушать, и жди его оценку.

WAV генерируется python3 (struct+math) на хосте, `adb push` на устройство,
проигрывание `aplay`/`tinyplay`. Для S24-тестов генерируй 24-битные WAV.

## Окружение сборки

- `./build.sh` — полная сборка (клонирует linux, busybox, tinyalsa, mkbootimg)
  → `out/boot-display-console-rescue.img` (rescue, ~18 МиБ, без Ubuntu).
- Основной Ubuntu-образ: `rootfs/tools/pack-boot-linux.sh` →
  `rootfs/out/boot-linux.img` (~53 МиБ, pivot-init → cust rootfs).
  Быстрая пересборка ядра: `make -C out/src/linux O=<abs>/out/build/linux-7.3.8
  ARCH=arm64 CROSS_COMPILE=aarch64-linux-gnu- Image.gz dtbs`, затем
  `rootfs/tools/pack-boot-linux.sh`. rescue: `tools/rebuild-rescue.sh`.
- На устройстве (Ubuntu): ALSA-карта `card 0 [XiaomiRedmi10C]`, `aplay`,
  `amixer`, `tinymix`, `tinyplay` доступны; debugfs регистров кодека —
  `/sys/kernel/debug/wcd937x-reg` (покер: `echo <addr> > файл` читает,
  `echo "<addr> <val>"` пишет; dmesg показывает значения).
- Состояние микшеров смотри `amixer -c 0 contents`, DAPM — `tinymix`.

## Подсказки по методологии (не решения)

- Сначала добейся **регистрации карты** и **одного работающего маршрута**
  (для начала — любой: динамик ИЛИ гарнитура), потом полируй.
- Сравнивай с Android: там можно снять дампы регистров кодека/RX-макро
  через debugfs regmap **во время воспроизведения** и сравнивать побайтово
  с Linux в том же состоянии. Это самый сильный инструмент.
- Смотри `dmesg`/`journalctl -k` на XRUN/underrun/SoundWire-ошибки во
  время воспроизведения.
- Формат PCM важен: Android-путь исторически использовал 24-бит
  (S24_3LE) на backend; проверь, что DAI согласует и что кодек получает
  ожидаемую ширину данных.
- Не списывай всё на ACDB/ADSP сразу: direct-PCM путь без DSP-обработки
  тоже может быть проверен (tinyalsa напрямую в Android).

## Что НЕ делать

- Не прошивать ничего (`fastboot flash` запрещён).
- Не трогать слот A / Android.
- Не воспроизводить музыку/реальные записи — только свои тестовые файлы.
- Не коммитить в чужие ветки; коммиты — только `Damir00109`, без
  атрибуции инструментов (см. AGENTS.md).
- Не удалять и не переписывать историю git.

## Контекст для честности

- Сборка ядра 7.3 уже содержит накопленные правки аудио-драйверов
  (wcd937x, lpass-*-macro, wcd-clsh-v2, soundwire/qcom) — они часть
  `kernel.patch`, выводы из них делать можно, но **доверять им слепо
  нельзя**: код мог содержать ошибки, именно поэтому звук и не работает.
- `git log` этой ветки содержит историю аудио-коммитов — можно смотреть,
  но не считай их истиной.
- Если совсем застрял — спроси пользователя, он помнит контекст.
  Не выдумывай результаты тестов: если не слушал — так и скажи.

Удачи. Начни с `aplay -l`, `amixer -c 0 contents`, `dmesg | grep -i audio`
и разведки вендорного DT/драйверов.
