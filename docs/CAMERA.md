# Камеры Redmi 10C (rain/fog, SM6225) — состояние

Обновлено: 2026-12-04. Все три сенсора снимают RAW10 на mainline Linux;
переключение между ними не требует перезагрузки.

## Железо и пути

| Камера | Сенсор | Модуль | CSIPHY | CSID | VFE | CCI | MCLK / RESET | Формат | Узел |
|---|---|---|---|---|---|---|---|---|---|
| Задняя | Samsung **S5KJN1** 50 МП | sunny | 0 | 0 | 0 (rdi0) | 0 | GPIO27 / GPIO18 | 4080×3072 RAW10 | `/dev/video0` |
| Передняя | Hynix **Hi556** 5 МП | aac | 2 | 1 | 1 (rdi0) | 1 | GPIO20 / GPIO24 | 2592×1944 RAW10 | `/dev/video4` |
| Depth | OmniVision **OV02B1B** 2 МП | aac | 1 | 2 | 2 (rdi0) | 1 | GPIO21 / GPIO65 | 1600×1200 RAW10 | `/dev/video8` |

Сенсоры:
- `s5kjn1 0-0010` — CCI0, 7-bit 0x10
- `hi556 1-0028` — CCI1, 7-bit 0x28
- `ov02b1b 1-003c` — CCI1, 7-bit 0x3c
- VCM `dw9768 0-000c` — GT9764, CCI0, 7-bit 0x0c (см. ниже)

Проводка совпадает с реально применённым DTBO (`ro.boot.dtbo_idx=58`):
MCLK2/reset18 для задней, MCLK0/reset24 для передней, MCLK1/reset65
(+ CSI mux gpio66/67) для depth.

## Быстрый захват

На устройстве (root):

```sh
raincam rear  [frames] [out.raw]    # 4080x3072, 'pgAA'
raincam front [frames] [out.raw]    # 2592x1944, 'pgAA'
raincam depth [frames] [out.raw]    # 1600x1200, 'Y10P'
```

`raincam` сам выключает старые линки, включает нужный маршрут
csiphy→csid→vfe, выставляет форматы на всех падах и делает захват.
Перезагрузка не нужна. Скрипт лежит в
`rootfs/tools/rain-overlay/usr/local/sbin/raincam`.

С хоста — сразу в PNG:

```sh
tools/camera/camshot.sh rear  [out.png] [frames]
tools/camera/camshot.sh front [out.png] [frames]
tools/camera/camshot.sh depth [out.png] [frames]
```

`camshot.sh` пушит `raincam`, делает **AE-пробу** (один кадр, оценка
среднего, при необходимости поднимает exposure/gain), забирает RAW и
конвертирует его `tools/camera/raw2png.py` (numpy + scipy + Pillow):
распаковка RAW10, **полноразмерный bilinear demosaic**, gray-world WB,
auto-levels, gamma. Это превью, а не colour-managed ISP. `AUTO=0`
отключает AE-пробу. Примеры: `docs/camera/rear-linux-full.jpg`,
`front-linux-full.jpg`, `depth-linux-full.jpg`.

## Форматы и порядок Байера

- Задняя/передняя: packed RAW10, V4L2 `pgAA` = `SGRBG10P`.
- Depth: packed RAW10, V4L2 `Y10P`.
- Задняя — **`SGRBG10`** (как и V4L2-формат). В одной из ранних версий
  ошибочно использовался `SBGGR10`: из-за этого цвет уходил в серый/
  зелёный. Проверка по RAW: у G-фаз `tl` и `br` средние совпадают
  (симметрия), у `SBGGR10` G-фазы расходятся на десятки кодов.
- Передняя — `SGRBG10`, depth — моно `Y10`.

## Счётчик/размер кадра

- Задняя: 15 667 200 Б на кадр (плюс выравнивание строки до 5104 Б:
  15 679 488 Б в файле).
- Передняя: 6 298 560 Б.
- Depth: 2 400 000 Б (проверено счётчиком CSID2 `0x00249f00`).

### Line stride (важно для rear)

У задней камеры VFE паддит каждую строку до **5104 Б**, а «полезная»
ширина RAW10 — 5100 Б (4080 px). Если распаковывать файл как сплошной
поток 5-байтовых групп, сдвиг на 4 Б каждой строки ломает фазу и даёт
горизонтальные полосы (видно как «каждый 5-й ряд»). `raw2png.py`
принимает `--stride 5104` и распаковывает построчно; `camshot.sh`
передаёт это для rear. У front/depth паддинга нет.

## Автоэкспозиция/баланс белого

Ядерных AE/AWB нет: сенсоры отдают RAW Bayer. Контролы V4L2
(`exposure`, `analogue_gain`, `digital_gain`, `vertical_blanking`)
доступны через subdev-узлы (`media-ctl -e "s5kjn1 0-0010"` и т.п.).
`camshot.sh` делает простой AE: снимает пробный кадр, считает среднее
после чёрного уровня и при необходимости поднимает gain/exposure
(rear: 4000/32 → до 4266/64; front: 2066/64 → gain до 240; depth:
768/124 → gain до 248), затем снимает финальный кадр. `AUTO=0`
отключает пробу. Для нормальной картинки нужен userspace ISP;
`raw2png.py` — минимальный вариант (полноразмерный bilinear demosaic,
gray-world, auto-levels, gamma). Калиброванные CCM/LSC/AWB из EEPROM
модуля пока не применяются.

## VCM GT9764 (автофокус) — чип живой, но mainline его не видит

Драйвер `dw9768` (compatible `giantec,gt9764`) привязан, узел
`/dev/v4l-subdev19`, но **VCM не ACK'ает на I2C из mainline**.

### В Android VCM работает

Это больше не гипотеза: с `debug_mdl=0xC020` CCI-лог при открытии
камеры 0 показывает **61 успешную транзакцию** к `sid 0x0c`
(`irq0:10` = Q0 report) и **ни одного NACK** (биты 27/28 статуса
`CCI_IRQ_STATUS_0` не выставлены). AF-алгоритм пишет DAC в 0x03:
0x175, 0x1fe, 0x24a, … То есть чип на этом экземпляре живой и
отвечает на 7-bit адрес **0x0c** (8-bit 0x18).

### Что именно делает Android при power-up

Из Chromatix `powerSetting` сенсора S5KJN1 и лога `CAM-SENSOR`:

1. `seq 8` — reset GPIO18 low;
2. `seq 13` — WL2866D (delay 5 мс);  `seq 15` — WL2866D (delay 3 мс);
3. `seq 8` — reset GPIO18 high;
4. `seq 0` — MCLK 19.2 МГц;
5. `seq 4` — cam_clk (GDSC).

Актуатор: `seq 4` (cam_vaf — в Android **dummy**) + GPIO102
(vendor GPIO 1269), затем CCI-записи. WL2866D в реальном DTBO
(`dtbo_idx=58`) инициализируется ровно как `0x04=0x4b, 0x0e=0x0f`.

### Точная init-последовательность из живого лога (2026-12-04)

Сняли полный лог переоткрытия камеры 0 (`debug_mdl=0xC020`,
`cam_cci`): первый блок к `sid 0x0c` —

```
addr type 1 data type 1 cmd_size 4
  reg 0x00 = 0x00
  reg 0x02 = 0x02
  reg 0x06 = 0x40
DAC 0x03 = 0x175   (далее 0x1fe, 0x24a, ...)
```

`dw9768_init` теперь пишет `0x00=0x00` первым, как вендор; это не
помогло (NACK остаётся), но последовательность приведена к стоковой.
Ещё разница: CCI-лог вендора переключает частоту на актуатор
(`curr_freq: 3, req_freq: 1`) и обратно на сенсор (`req_freq: 3`);
в mainline пробовали 100 кГц, 400 кГц и 1 МГц.

Попытка импульса `EN` WL2866D (low→high в probe) привела к падению
телефона при загрузке — эксперимент откачен.

### Что повторено в Linux

- Адрес 0x0c, 8-bit регистры, разные формы транзакций (`i2cack`,
  `i2cerr`, raw `I2C_RDWR`), скорости CCI 100 кГц / 400 кГц / 1 МГц.
- `cam_vaf` GPIO102 high, в том числе **low→high после** включения
  питания (gpiod и pinctrl `output-high/bias-disable/2 mA`).
- WL2866D: `0x0e=0x0f`, `0x0e=0x0a`, а также полный power-cycle
  `0x00 → 0x0a/0x0f` **до** старта стрима; init теперь строго как в
  стоковом DTBO (`0x04`, `0x0e`, без лишних 0x03/0x05/0x06).
- Задняя камера стримит (MCLK/reset активны), EEPROM 0x51 отвечает;
  полный скан 0x08..0x77 на `/dev/i2c-0` и `/dev/i2c-1` — 0x0c NACK.

### Вывод

Чип исправен (Android ACK), адрес и последовательность питания
известны, но в mainline он не отвечает. Остаётся электрическая часть,
которой мы не управляем: вход load-switch/VDD/VDDIO VCM (в стоке
`cam_vaf` — dummy, GPIO102 — единственный явный ключ; возможно, VDD
приходит с PM8008 L5P, которого нет в применённом DTBO, либо ключ
GPIO102 коммутирует не тот рейл). Дальше нужен мультиметр на VDD/VDDIO
VCM или сравнение вендорского CCI power-trace на уровне регистров.

Модель DT: `vdd-supply = cam_vaf` (2.8 В через GPIO102),
`vin-supply = vcm_vin` (1.8 В always-on — VDDIO модуля).

## Ограничения

- Одновременный стрим с нескольких камер не проверялся (маршруты
  независимы, но CAMSS-ресурсы общие).
- Задняя/передняя отдают Bayer; без userspace ISP цвета условные.
- Depth — моно; для depth-map нужен стерео/структурированный свет,
  это отдельная задача.
- VCM/AF — см. выше.

## Ссылки

- `docs/CAMERA-DEPTH.md` — история depth, регистры OV02B1B, даташит.
- `docs/CAMERA-CHROMATIX.md` — разбор вендорских `.bin`.
- `tools/camera/` — `raincam`, `camshot.sh`, `raw2png.py`, отладочные
  утилиты (`i2cack`, `i2cerr`, `eetool`, `dactest.sh`).

## 2026-12-11: статический разбор питания VCM (DTBO + Chromatix)

Разобрал стоковый `dtbo.img` (Android DTBO: BE-заголовок, 32 записи,
`dtc -I dtb -O dts`) и `com.qti.sensormodule.c3q_sunny_s5kjn1.bin`
(`tools/qti-chromatix-parser --json`).

- В камера-оверлее `qcom,actuator0` (`cci-master = 0`) объявляет
  `cam_vaf-supply = <&L5P>` (2.8 В), и `__symbols__` действительно
  связывает его с **PM8008 L5P**.
- Но `khaje.dtsi` держит `&pm8008_8`/`&pm8008_9` в `status = "disable"`,
  а `fog.dtsi`/`fog-khaje-idp-nopmi-overlay.dts` его не включают.
  L5P не регистрируется, и вендорский драйвер получает dummy-regulator
  (`supply cam_vaf not found, using dummy regulator`).
  **Вывод: гипотеза «VDD VCM не поднимается из-за отсутствия PM8008
  L5P» неверна — в стоке PM8008 тоже выключен, а VCM работает.**
- WL2866D даёт только DVDD1/DVDD2/AVDD1/AVDD2 (1.2/1.05/2.8/2.8 В);
  1.8 В VDDIO — отдельный рейл модуля.
- Chromatix `actuatorDriver`/`powerSetting` содержит только
  `slaveAddr`/`registerData`/`delayUs` (I2C-записи и задержки), без
  регуляторов/GPIO. Рейлами VCM управляет power-последовательность
  сенсора: dummy `cam_vaf` + **GPIO102** (2.8 В load switch).

Остаются: тайминг/полярность GPIO102, фактическое 1.8 В на VDDIO VCM
(замер исключён), электрика CCI. Методика разбора DTBO/бина —
`worklog/2026-12-11-vcm.md`.

## 2026-12-11: живая проверка питания VCM и грабли CCI

На fp-ядре 7.3.8, задняя камера стримит (`raincam rear 60`):

| момент | gpio102 | sensor 0x10 | VCM 0x0c |
|---|---|---|---|
| стрим идёт | **high** | probe=ACK, read 0x00 = 0x00 | **probe=NACK** |
| после стрима | low | — | — |

То есть `cam_vaf` (VDD 2.8 В) действительно поднимается на время
стрима (afvdd-потребитель s5kjn1), сенсор на той же CCI отвечает, а
VCM свой адрес не подтверждает. Значит VDD есть; остаются VDDIO
(1.8 В модуля) / электрика / сам чип. PM8008 L5P тут ни при чём
(см. выше).

**Грабли:** полный скан CCI (`i2cack /dev/i2c-0`, адреса 0x08..0x77)
**во время стрима** уронил SoC в ребут. Одиночные `i2cprobe` по
0x10/0x0c безопасны. Для отладки VCM использовать только
`/root/fp/i2cprobe <bus> <addr> [reg]`, без сканов во время стрима.

## 2026-12-12: живой DTBO idx 58 и GPIO102 при открытой камере

- `ro.boot.dtbo_idx=58`, в `dtbo_a` **61** запись (в прежнем разборе были
  только 0..31). Извлекли применённую запись 58 из живого раздела: она
  совпадает с dtbo-11 — `qcom,actuator0`: `cci-master=0`,
  `regulator-names="cam_vaf"` (dummy), `gpios=<&tlmm 102 0>` label
  `CAM_VAF0`, pinctrl `cam_sensor_rear0_vaf_active` (`output-high`,
  drive 2 mA, `bias-disable`). Ничего нового.
- **Исправлена ошибка прошлого вывода про pinctrl.** Наблюдение
  «pin 102 UNCLAIMED» было снято при *выключенном экране / закрытой
  камере*. С реально открытой камерой (`pinmux-pins`, debugfs):
  `pin 102 (GPIO_102): 5c1b000.qcom,cci0:qcom,actuator0 400000.pinctrl:1269
  function gpio group gpio102` — вендор **действительно забирает gpio102**
  и применяет VAF-стейт (active-high). `pin 18` — `qcom,cam-sensor0`.
  Значит GPIO102 = VAF enable **подтверждён**.
- Отсутствие `debugfs` в Android: он не смонтирован, `mount -t debugfs`
  работает; `/sys/kernel/debug/gpio` по-прежнему не читать (паника),
  `pinmux-pins` безопасен.

## 2026-12-12: порядок питания VCM исправлен (фикс DTS)

- В fp-дереве `cam_vaf` был `always-on`/`boot-on`: VDD (gpio102)
  поднимался на ~1 с, **до** VDDIO (gpio54/WL2866D), и больше не цикл.
- Стоковый порядок: VDDIO+рельсы → VAF при старте сессии (`s5kjn1`
  включает `afvdd` в `power_on`, `dw9768` — `vdd` на runtime resume).
- Убрали `always-on`/`boot-on`, пересобрали DTB, прошили. Проверено:
  gpio102 = `out low` в буте, `out high` во время стрима.
- **VCM всё равно NACK.** Значит последовательность не была причиной;
  фикс оставлен как корректный (main-дерево уже без always-on).

## 2026-12-12 (итог): VCM — hardware blocker, софт закрыт

Проверено и исключено: адрес `0x0c` (7-bit, из Chromatix `0x18>>1`),
формат 8 бит и **16 бит** (вендор пишет в `0x03` двухбайтные DAC:
`cmd 0x39`, payload `01 f1`), запись без чтения, чтение, частоты
100k/400k/1M, полный и частичный скан адресов, VDD 2.8 В (gpio102 high
подтверждён), VDDIO (gpio54 high), все 4 канала WL2866D
(`0x0e=0x0f`/`0x0a`, `0x02=0x00`), порядок питания, CCI0 и CCI1.
При этом сенсор `0x10` на той же шине отвечает ACK.

Чип на шине не появляется ни по одному адресу ⇒ питание VCM/сам чип.
Без замера (вскрытие запрещено) или донорского модуля дальше нельзя.
Отчёт: `worklog/VCM-GT9764-report.md`.
