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

`camshot.sh` пушит `raincam`, забирает RAW и конвертирует его
`tools/camera/raw2png.py` (numpy + Pillow): распаковка RAW10, 2×2 box
demosaic, gray-world WB, gamma. Это превью, а не colour-managed ISP.

## Форматы и порядок Байера

- Задняя/передняя: packed RAW10, V4L2 `pgAA` = `SGRBG10P`.
- Depth: packed RAW10, V4L2 `Y10P`.
- **Задняя камера реально отдаёт порядок BGGR** (`SBGGR10`), хотя
  V4L2-формат помечен `SGRBG10`. Если конвертировать как SGRBG10, картинка
  зелёная; `camshot.sh` для rear использует `SBGGR10`.
- Передняя — `SGRBG10`, depth — моно `Y10`.

## Счётчик/размер кадра

- Задняя: 15 667 200 Б на кадр (плюс выравнивание строки до 5104 Б:
  15 679 488 Б в файле).
- Передняя: 6 298 560 Б.
- Depth: 2 400 000 Б (проверено счётчиком CSID2 `0x00249f00`).

## Автоэкспозиция/баланс белого

Ядерных AE/AWB нет: сенсоры отдают RAW Bayer. Контролы V4L2
(`exposure`, `analogue_gain`, `vertical_blanking`) доступны через
subdev-узлы (`media-ctl -e "s5kjn1 0-0010"` и т.п.). Для нормальной
картинки нужен userspace ISP; `raw2png.py` — минимальный вариант
(2×2 binning, gray-world, gamma).

## VCM GT9764 (автофокус) — не поднимается

Драйвер `dw9768` (compatible `giantec,gt9764`) привязан, узел
`/dev/v4l-subdev19`, но **VCM не ACK'ает на I2C**.

Что проверено:

- Адрес **0x0c** (7-bit) подтверждён дважды: в Chromatix-бине модуля
  (`actuatorDriver`, 8-bit 0x18) и в живом Android CCI-логе:
  `set param sid 0xc`, записи в регистры 0x02/0x03 (DAC).
- Питание: `cam_vaf` (GPIO102, active-high) включён; WL2866D все выходы
  (`0x0e=0x0f`) или ровно задние (`0x0a`); MCLK/Reset задней камеры идут.
- Просканированы **все** 7-bit адреса 0x08..0x77 на обоих CCI-мастерах
  (`/dev/i2c-0`, `/dev/i2c-1`) при включённом VAF и стриме задней камеры:
  отвечают только сенсор 0x10 и EEPROM 0x51; 0x0c — NACK.
- Пробованы разные формы транзакций (`i2cack`, `i2cerr`), low→high
  последовательность VAF, `regulator-always-on`, все выходы WL2866D.
- В Android AF-алгоритм пишет DAC (0x175, 0x1fe, 0x24a, …), но это лишь
  CCI-записи; физическое движение линзы на этом экземпляре не подтверждено.

Вывод: похоже на аппаратную/модульную особенность (VCM не отвечает или
его VDD не приходит через доступные нам ключи). Со стороны mainline
сделано всё, кроме физического доступа к питанию VCM. Модель питания
исправлена: `vdd-supply = cam_vaf` (2.8 В через GPIO102),
`vin-supply = vcm_vin` (1.8 В, всегда включён — VDDIO модуля).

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
