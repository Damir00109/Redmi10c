# Камерный AF-мотор (VCM GT9764): как он работает

Дата: 2026-12-10. Статический разбор: mainline `dw9768.c`, DT,
Chromatix-бин S5KJN1, стоковый DTBO, журнал CCI из `docs/CAMERA.md`.

Уточнение: «мотор» здесь один — **VCM (voice coil motor)** в задней
камере (S5KJN1, модуль sunny). Передняя Hi556 и depth OV02B1B —
фиксированный фокус, моторов у них нет.

## 1. Что это физически

- Катушка в магнитном поле; ток через неё двигает линзу.
- Драйвер GT9764 задаёт ток 10-битным кодом (0..1023): примерно
  `I = code / 1023 * 100 мА` (для DW9768-совместимой шкалы).
- Обратной связи нет: AF работает **open-loop** — алгоритм меняет
  код и оценивает резкость по кадру (CAF) или по PDAF-данным.
- AAC (ring control) в чипе гасит колебания после шага; регистры
  0x02/0x06/0x07 задают режим и время колебания (Tvib).
- `t_OPR` (~1 мс) — пауза после снятия power-down перед I2C.

## 2. Вендорская конфигурация (Chromatix `actuatorDriver`)

Из `com.qti.sensormodule.c3q_sunny_s5kjn1.bin` (все три варианта
модуля — sunny/aac/ofilm — идентичны):

```
module_version = 1.0.0
actuatorName    = "gt9764"
actuatorID      = 4
slaveAddress    = 0x18        (8-bit write) -> 7-bit 0x0c
i2cFrequencyMode= 1 (FAST, 400 кГц)
actuatorType    = 0 (VCM)
dataBitWidth    = 10
powerUpSequence = 1 x { configType=VAF(4), value=0, delay=1 ms }
powerDownSequence=1 x { configType=VAF(4), value=0, delay=1 ms }
```

Регистровая часть (`registerParam`):

```
regAddrType = 1     (1 байт адреса)
regDataType = 2     (2 байта данных!)
registerAddr= 0x03  (DAC)
registerData= 0
operation   = 1     (WRITE_DAC)
delayUs     = 0
hwMask      = 0
hwShift     = 0
dataShift   = 0
```

То есть **DAC — 16-битная запись в регистр 0x03** (используются
10 бит), без маски/сдвига. Это ровно то, что делает mainline
`i2c_smbus_write_word_swapped(client, 0x03, val)`.

`initSettings` (4 записи, 8-битный адрес / 8-битные данные):

```
0x00 = 0x00
0x02 = 0x02
0x06 = 0x40
0x07 = 0x6f
```

`deInitSettings` — пусто.

`tunedParams`:

```
region: macroStepBoundary=400, infinityStepBoundary=0,
        qValue=1.0, codePerStep=128
forwardDamping:  1 scenario, 1 region: dampingStep=0x3ff,
                 dampingDelayUs=1000, hwParams=0
backwardDamping: то же самое
```

То есть при смене направления вендор пишет «демпфирующий» шаг 0x3FF
(максимальный ток), ждёт 1000 мкс и только потом едет в новую точку.
Mainline этого не делает — пишет целевой DAC сразу.

## 3. Mainline-драйвер `dw9768.c` (giantec,gt9764)

Узлы DT (fog):

```
cam_vaf: regulator-fixed 2.8 В на gpio102 (CAM_VAF0), active high,
         startup-delay 5 мс
vcm_vin: regulator-fixed 1.8 В always-on
cam_vcm: actuator@c { compatible="giantec,gt9764"; reg=<0x0c>;
                      vin-supply=<&vcm_vin>; vdd-supply=<&cam_vaf>; }
```

Поток:

1. **probe**: получает регуляторы, создаёт
   `V4L2_CID_FOCUS_ABSOLUTE` 0..1023, регистрирует subdev
   (`MEDIA_ENT_F_LENS`). При включённом CONFIG_PM питание **не**
   включается.
2. **open** (`/dev/v4l-subdevN` или активация lens-focus линка) →
   `pm_runtime_resume_and_get` → `dw9768_runtime_resume`:
   - `regulator_bulk_enable(vin, vdd)` (1.8 В всегда, затем 2.8 В
     через gpio102);
   - `usleep(1 мс)` (t_OPR);
   - `dw9768_init`: `0x00=0`, `0x02=0`, 1 мс, `0x02=0x02` (AAC),
     `0x06 = aac_mode<<5` (по умолчанию 2 → 0x40), при необходимости
     `0x07`, затем рампа DAC 0→focus шагами по 16.
3. **`V4L2_CID_FOCUS_ABSOLUTE`** → `dw9768_set_ctrl` →
   `i2c_smbus_write_word_swapped(0x03, val)` — один I2C-перевод.
4. **close / autosuspend** → `dw9768_release`: рампа DAC вниз,
   `0x02 = PD`, t_OPR, регуляторы off.

DT-свойства (необязательные): `dongwoon,aac-mode` (по умолч. 2),
`dongwoon,clock-presc` (1), `dongwoon,aac-timing` (0x20),
`dongwoon,move-delay-us` (вычисляется).

## 4. Сравнение mainline ↔ вендор

| параметр | вендор | mainline | вывод |
|---|---|---|---|
| адрес | 0x0c (0x18) | 0x0c | ок |
| I2C | FAST 400 кГц | пробовали 100k/400k/1M | ок |
| init 0x00 | 0x00 | 0x00 | ок |
| init 0x02 | 0x02 | 0x02 (после 0 и 1 мс) | ок |
| init 0x06 | 0x40 | 0x40 (aac_mode=2) | ок |
| init 0x07 | **0x6f** | **не пишется** (default 0x20) | **добавить `dongwoon,aac-timing = <0x6f>`** |
| DAC | 16-bit @0x03 | word @0x03 | ок |
| power | VAF, 0, 1 мс | vin+vdd (gpio102), 1 мс | ок |
| damping/ringing | 0x3ff + 1000 мкс | нет | опционально |

Итог: **последовательность mainline почти совпадает с вендором**;
единственное отличие в init — регистр 0x07 (AAC timing). Оно влияет
на время/характер хода, но **не может быть причиной NACK**.

## 5. Почему тогда NACK

Чип в Android ACK'ает на 0x0c, а в mainline — нет. Раз последовательность
и адрес совпадают, остаётся электрика/шина:

1. **VDD 2.8 В.** В вендорском DTBO `cam_vaf` — dummy, а gpio102
   (`CAM_VAF0`) — единственный явный ключ. В mainline `cam_vaf` —
   fixed-регулятор на gpio102. Если реальный VDD VCM приходит не с
   gpio102, а с **WL2866D** или **PM8008 L5P** (которого в applied
   DTBO нет и который в mainline не поднят), то чип обесточен.
2. **VDDIO 1.8 В.** Смоделирован как always-on `vcm_vin`; если на
   модуле он коммутируется WL2866D, mainline его не включает.
3. **Порядок питания.** Вендор поднимает WL2866D (seq 13/15) и
   MCLK/GDSC до CCI-обращений; в mainline WL2866D инициализируется,
   но проверять надо фактическое наличие 2.8/1.8 В на VCM.
4. **Шина CCI.** 0x0c висит на CCI0 вместе с сенсором 0x10; сенсор
   стримит, значит шина жива. NACK именно от VCM → питание
   вероятнее, чем шина (pull-up'ы общие с сенсором).
5. **Сброс/clock.** У VCM нет своего reset/MCLK; он питается от
   модульных рельсов. Если модуль (WL2866D) в mainline в другом
   состоянии, VCM может быть без питания.

Проверка на железе:
- мультиметром: VDD (2.8 В) и VDDIO (1.8 В) на контактах VCM при
  стриме rear в Android и в Linux;
- gpio102: уровень 1 в Linux (после open subdev), 0 в suspend;
- WL2866D: `0x0e=0x0f`, `0x04=0x4b` — и что его выходы реально
  доходят до VCM;
- если VDD подтверждён, но NACK остаётся — проверить, не переводит
  ли TEE/CCI mux шину в другой режим (вендор переключал CCI freq
  3→1 на актуатор).

## 6. Как управлять, когда заработает

- Через V4L2: `v4l2-ctl -d /dev/v4l-subdev19 --set-ctrl focus_absolute=N`
  (0..1023). Открытие узла само включает питание и делает init.
- Или напрямую I2C: init `00=00, 02=02, 06=40, 07=6f`, затем
  16-битная запись в 0x03 (big-endian: 0x03=MSB, 0x04=LSB).
- Для «как в Android»: перед сменой направления писать 0x3FF,
  ждать 1 мс, затем целевой код (демпфирование).
- Автофокус (поиск максимума резкости) — отдельный userspace-
  алгоритм; в mainline его нет.

## 7. Что добавлено в код/DT (предложение)

1. В `cam_vcm` добавить:
   ```
   dongwoon,aac-timing = <0x6f>;
   ```
   чтобы init совпал с вендорским (0x07=0x6f).
2. Опционально `dongwoon,aac-mode = <2>;` (и так default).
3. Ничего больше для базового движения не нужно; damping — только
   для качества AF.

## 8. Ограничения анализа

- `powerSetting` вендора расшифрован как {configType=VAF, value=0,
  delay=1 мс} по схеме XML Chromatix; семантика `value=0` (on/off)
  по бинарю неоднозначна.
- Точный источник VDD VCM (gpio102 vs WL2866D vs PM8008 L5P) без
  схемы/мультиметра не доказан — это главный оставшийся вопрос.
