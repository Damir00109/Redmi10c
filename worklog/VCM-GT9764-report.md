# Redmi 10C (SM6225 Khaje): VCM GT9764 не отвечает в mainline — полный отчёт

Документ для внешнего разбора (Gemini / ChatGPT). Всё ниже — проверено на
живом устройстве, кроме мест, где явно сказано «не проверено».

## 1. Железо и цель

- Xiaomi Redmi 10C, кодовые имена `fog`/`rain`, SoC Qualcomm SM6225
  «Khaje» (QCM2290-родственный), 4/64.
- Задняя камера: Samsung **S5KJN1** 50 МП, модуль «sunny»
  (`c3q_sunny_s5kjn1`), RAW10 4080×3072, 4 MIPI lanes, CCI master 0,
  сенсор на 7-bit адресе **0x10**.
- Актуатор автофокуса: Giantec **GT9764** (регистрово совместим с
  DW9768), 7-bit адрес **0x0c** (8-bit 0x18), тот же CCI master 0.
- Передняя: Hi556 5 МП (CCI master 1, 0x28), depth: OV02B1B 2 МП
  (CCI master 1, 0x3c). Они работают.
- Камерный PMIC: **WL2866D** (4 LDO: DVDD1 1.2 В, DVDD2 1.05 В,
  AVDD1 2.8 В, AVDD2 2.8 В), I2C 0x28.
- Второй PMIC: **PM8008** (L1P..L7P). В стоке **выключен**
  (`status = "disable"` в `khaje.dtsi`, плата fog его не включает).
- Цель: заставить VCM работать в mainline Linux (Ubuntu 26.04,
  ядро 7.3.8 + наш патч). В Android автофокус работает.

## 2. Что известно из Android (эталон)

Снято на этом же аппарате с `debug_mdl=0xC020` (CCI trace):

- к `sid 0x0c` идёт **61 успешная транзакция**, **ни одного NACK**
  (биты 27/28 `CCI_IRQ_STATUS_0` не выставлены);
- инициализация VCM: `0x00=0x00`, `0x02=0x02`, `0x06=0x40`;
- AF-алгоритм пишет DAC в `0x03`: 0x175, 0x1fe, 0x24a, …
- в dmesg: `qcom,actuator ... supply cam_vaf not found, using dummy
  regulator` — то есть **в Android питание VCM не управляется
  регулятором** (`cam_vaf` — dummy, PM8008 выключен).
- `regulator_summary` в Android **не содержит** ни `cam_vio`, ни
  `cam_vana`, ни `cam_vdig`, ни `cam_vaf` — это dummy/board-рельсы.

### Порядок включения камеры в Android (логгер 50 мс + dmesg)

Задняя:

| t, с | событие |
|---|---|
| 102.0749 | WL2866D: read 0x0e=0, write **0x02=0x8f** (discharge), gpio54 (IOV) high |
| 102.0753 | read 0x04=0x4b, write **0x0e=0x02** → DVDD2 1.05 В |
| 102.0869 | read 0x0e=0x02, write **0x02=0x8f**, read 0x06=0x80, write **0x0e=0x0a** → AVDD2 2.8 В |
| 102.1000 | `cam_clk` (regulator.2) |
| 102.1336 | actuator: `cam_vaf` → **dummy regulator** |
| 102.210 | `gcc_camss_top_gdsc` 0→5, consumer `cam-sensor0` |
| 102.440 | CSIPHY0: 880 мВ, затем 1200 мВ |

Передняя: 106.345 AVDD1 2.8 В (`0x05=0x80`, `0x0e=0x04`), 106.353
DVDD1 1.2 В (`0x03=0x64`, `0x0e=0x05`), 106.361 `cam_clk`, 106.480
GDSC, 106.680 CSIPHY2 880/1200 мВ.

Вывод: вендор включает WL2866D **по каналам** (битовая маска 0x0e)
с **discharge 0x02=0x8f** перед каждым включением. VCM в этой
последовательности **никак не участвует** — `cam_vaf` dummy.

## 3. Что известно из вендорского кода

- `techpack/camera-bengal/.../cam_actuator_core.c`: у актуатора ровно
  одна запись питания:
  ```c
  power_setting[0].seq_type  = SENSOR_VAF;
  power_setting[0].seq_val   = CAM_VAF;
  power_setting[0].config_val = 1;
  power_setting[0].delay      = 2;
  ```
  Никаких GPIO/VDDIO/ reset в коде актуатора нет.
- `cam_actuator_slaveInfo_pkt_parser`: `cci_client->sid =
  slave_addr >> 1` (0x18 → 0x0c), `i2c_freq_mode`/`addr_type`/
  `data_type` — из Chromatix.
- Chromatix `com.qti.sensormodule.c3q_sunny_s5kjn1.bin`, узел
  `actuatorDriver`: `slaveAddr = 0x18`, `addr_type = 1`,
  `data_type = 1` (8/8), питание — одна запись `SENSOR_VAF`
  (delay 4). `regSetting` актуатора:
  ```
  0x00 = 0x00
  0x02 = 0x02
  0x06 = 0x40
  0x07 = 0x6f
  ```
- WL2866D vendor driver (`techpack/.../wl2866d.c`): при power-on
  сначала `0x02=0x8f` (discharge), затем по каналам; `enable_i2c_pullup()`
  поднимает gpio54. Полная таблица: `0x03=0x64`, `0x04=0x4b`,
  `0x05=0x80`, `0x06=0x80`, `0x0e` — маска каналов.
- PM8008: `khaje.dtsi` `&pm8008_8 { status = "disable"; }`, плата fog
  не включает; DTBO лишь ссылается на `&L5P` для `cam_vaf`, но
  регулятор не регистрируется → dummy.

## 4. Что сделано в mainline и что получилось

### Питание/DT

- `cam_vaf` — `regulator-fixed` 2.8 В на **GPIO102** (`CAM_VAF0`),
  `enable-active-high`, `startup-delay-us = 5000`.
- `vcm_vin` — dummy `regulator-fixed` 1.8 В, `regulator-always-on`.
- VCM-узел: `vin-supply = <&vcm_vin>`, `vdd-supply = <&cam_vaf>`,
  `dongwoon,aac-timing = <0x6f>`, `dongwoon,clock-presc = <0>`.
- WL2866D `inits` приведены к вендорской последовательности
  (discharge + побитовые 0x0e) вместо простого `0x04=0x4b, 0x0e=0x0f`.

### Проверки

| проверка | результат |
|---|---|
| `cam_vaf`/gpio102 во время стрима | **high**, 2.8 В |
| `cam_vaf` always-on с загрузки (DT `regulator-always-on`) | gpio102 **high с boot**, use=1 |
| сенсор 0x10 во время стрима | **ACK**, reg 0x00 = 0x00 |
| VCM 0x0c (address-only probe) | **NACK** (`-ENXIO`) |
| VCM 0x0c (read reg 0x00) | **NACK** |
| VCM subdev open (`v4l2-ctl -d /dev/v4l-subdev19`) | `-ENXIO` |
| WL2866D вендорская последовательность | применена, VCM всё равно NACK |
| VCM init 0x07=0x6f / 0x06=0x40 | применён, VCM всё равно NACK |
| CCI 100 кГц / 400 кГц / 1 МГц | NACK на всех |
| транзакции 1/2/3 байта, I2C_RDWR и SMBus | NACK |
| скан адресов 0x08..0x77 на i2c-0 и i2c-1 | 0x0c нет; 0x51 (EEPROM), 0x59 и др. есть |
| PM8008 (0x8/0x44) | ENXIO, чип не отвечает |
| Android CCI (эталон) | 0x0c ACK, 61 транзакция |

Важно: во время стрима задней камеры **сенсор 0x10 ACK**, то есть CCI
и питание сенсора в порядке; VCM на той же шине — NACK.

## 5. Гипотезы, которые уже опровергнуты

1. **«Нет PM8008 L5P → нет VDD VCM»** — PM8008 выключен и в стоке,
   `cam_vaf` там dummy; VCM в Android работает.
2. **«VDD не подан»** — gpio102 high и во время стрима, и always-on
   с загрузки; VCM всё равно NACK.
3. **«VDD должен быть раньше VDDIO/MCLK»** — always-on с boot не
   помог.
4. **«Неверная последовательность WL2866D»** — вендорская
   (discharge + по каналам) применена; NACK остался.
5. **«Неверный адрес/тип»** — 0x0c/8-bit подтверждены Android-логом
   и Chromatix (`slaveAddr 0x18 >> 1`).
6. **«Скорость CCI»** — 100k/400k/1M, NACK.
7. **«Нет инициализации 0x07=0x6f»** — добавлена, NACK.

## 6. Что осталось (гипотезы для разбора)

- **VDDIO 1.8 В VCM** может быть отдельным рельсом модуля, которого
  нет в mainline (сенсор при этом работает — возможно, его I/O
  питается иначе). В Android этот рельс тоже не в `regulator_summary`.
- **GPIO102 может быть не VDD VCM**, а другим сигналом (в стоковом
  camera DT его нет; Android-стек его не трогает — возможно, это
  strap загрузчика/PMIC).
- **PD/reset VCM** может быть привязан к другому пину (reset сенсора
  GPIO18? load-switch? level shifter?), который mainline дёргает иначе.
- **Электрика**: подтяжки/уровни CCI, коннектор, сам чип.
- **CCI-контроллер mainline** может не поддерживать специфическую
  транзакцию VCM (но сенсор на той же шине работает, а Android-лог
  подтверждает чип).

## 7. Ограничения

- Вскрытие телефона и мультиметр **запрещены** (риск повредить,
  распиновка неизвестна).
- `fastboot boot` на этом ABL не работает (`Load Error`); тесты —
  только `fastboot flash boot_b` + `set_active b`. Из Android в
  fastboot надёжно `adb shell 'setprop sys.powerctl reboot,bootloader'`,
  из Ubuntu — `adb shell 'reboot bootloader'` (не `adb reboot
  bootloader`).
- `/sys/kernel/debug/gpio` на **Android vendor-ядре** роняет SoC в
  ребут — не читать. CCI-трейс включается
  `cam_utils.debug_mdl=0xC020` (debugfs).

## 8. Что хотелось бы получить от внешнего разбора

1. Известны ли особенности GT9764/DW9768: PD-пин, VDDIO, адрес,
   порядок power-up, требования к I2C (частота, repeated start)?
2. Как в модуле «sunny S5KJN1» питается VCM (VDD/VDDIO): от WL2866D,
   PM8008, PM6125 LDO или always-on? Есть ли load switch/GPIO?
3. Что можно проверить **программно, без замера**, чтобы отличить
   «нет VDDIO» от «чип/шина»:
   - pinctrl/regulator состояния;
   - CCI-регистры и очередь;
   - запуск вендорского HAL на mainline (bionic-chroot + QSEECom-шим)
     и сравнение его CCI-последовательности;
   - чтение EEPROM модуля (0x51) и tuning bin на предмет калибровки
     VCM/питания.
4. Может ли `cam_vaf`/GPIO102 быть активным **low** или требовать
   импульса, а не постоянного high?
5. Любые известные квирки S5KJN1 + GT9764 на mainline (например,
   необходимость MCLK/CCI до VDDIO, или VDDIO от AVDD2).

## 9. Полезные команды/факты

- Адрес VCM: 7-bit 0x0c; Android CCI `sid 0x0c`; Chromatix
  `slaveAddr 0x18` (8-bit).
- Инициализация: 0x00=0x00, 0x02=0x02, 0x06=0x40, 0x07=0x6f.
- Питание Android: WL2866D 0x28, discharge 0x02=0x8f, затем
  `0x0e` маска; VCM `cam_vaf` = dummy.
- Mainline: `dw9768` (compatible `giantec,gt9764`) на CCI0 0x0c;
  `cam_vaf` = fixed 2.8 В на GPIO102; `vcm_vin` = dummy 1.8 В.
- Во время стрима: сенсор 0x10 ACK, VCM 0x0c NACK; gpio102 high.

## 10. Итог 2026-12-11 (после pinctrl/regulator проверок)

**GPIO102 исключён.** В Android (vendor-ядро) `/sys/kernel/debug/pinctrl/
400000.pinctrl/pinmux-pins`:

```
pin 102 (GPIO_102): (MUX UNCLAIMED) (GPIO UNCLAIMED)
pin 18  (GPIO_18):  (MUX UNCLAIMED) (GPIO UNCLAIMED)
pin 22/23/29/30:    5c1b000.qcom,cci0 function cci_i2c
```

То есть вендорский камерный стек GPIO102 **не занимает**; `cam_vaf` в
Android — dummy. Наша mainline-модель `cam_vaf` на GPIO102 —
неподтверждённая гипотеза, её нельзя использовать как доказательство.

**Состояния регуляторов Android ↔ Ubuntu:** нет ни одного камерного
1.8 В рельса, который был бы включён в Android и выключен в Ubuntu;
наоборот, в Ubuntu включено больше (`l2/l3/l5/l14/l22/l23`). PM8008-
рельсов (L5P/L7P) нет ни там, ни там. То есть «забытого» управляемого
рельса в mainline не видно.

**Вердикт:** причина NACK физически не локализована; это
**hardware/board-integration blocker**. Доказано: Android общается с
GT9764 по 0x0c, mainline при работающем сенсоре S5KJN1 получает NACK.
Не доказано: отсутствие VDDIO, неисправность чипа, вина PM8008/GPIO102.
Дальнейшие неподтверждённые правки DTS не делать.

**Что оставалось бы проверить (только при появлении схемы/доступа):**
1. фактическую маршрутизацию VDD/VDDIO GT9764 (какие LDO/ключи);
2. реальный power cycle VDD (AN971: ≥100 мс off, ≤0.2 В, 2 мс после
   VDD min);
3. соответствие patched dw9768 реальному GT9764 (10-битный DAC, PD-бит
   0x02, задержки, compatible).

**Внешние разборы (Gemini/ChatGPT) сошлись на том же:** VDD и VDDIO —
разные линии, оба нужны; PD-пина у GT9764, по данным Giantec, нет;
аналогия Lenovo (WL2868C LDO5/LDO7) к WL2866D напрямую не переносится;
PM8008 L7P маловероятен, т.к. его нет в рабочей Android-конфигурации.
