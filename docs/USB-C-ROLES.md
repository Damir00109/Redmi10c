# USB-C roles / OTG на Redmi 10C (SM6225)

Состояние на 2026-12-03. Порт работает в **DRP + Try.SNK**; проверены обе
стороны:

- **sink/device** — зарядка и ADB от ПК/зарядки;
- **host/OTG** — USB-C тач-дисплей (WCH) запитался от телефона, тач-
  контроллер энумерировался, координаты касаний приходят в `/dev/input`.

Видео по Type-C на этом железе невозможно: у телефона нет DP alt-mode, а
дисплей не передаёт видео по Type-C (подтверждено владельцем). Type-C даёт
только **питание + USB-тач**; видео — отдельным входом (HDMI) или никак.

## Железо

| Блок | Адрес | Роль |
|---|---|---|
| DWC3 | `4e00000.usb` (+ QSCRATCH `4ef8800.usb`) | USB 2.0 HS контроллер, `dr_mode = "otg"` |
| SMB1351 | I2C `0x55` (i2c-3) | зарядник + **5 В OTG boost** (`CMD_CHG_REG 0x32`, bit 0) |
| WUSB3801 | I2C `0x60` (i2c-3) | CC-контроллер, IRQ `gpio93` (level-low) |
| FUSB303 | I2C `0x21` | не отвечает (NACK) — на этой плате не используется |

WUSB3801 инициализируется в **DRP + Try.SNK**: `CTRL0 (0x02) = 0x24`
(role=DRP, TRY_SNK, current=default, ACC enabled) — то же значение, что пишет
стоковый вендорский драйвер (`wusb3801_set_mode: mode (0x24)`).

## Что изменено в mainline

### DTS (`sm6225-xiaomi-fog.dts`)

- `smb1351@55` получил label `smb1351` и child-узел:

  ```dts
  smb1351_otg: regulator {
      regulator-name = "smb1351-otg";
      regulator-min-microvolt = <5000000>;
      regulator-max-microvolt = <5000000>;
  };
  ```

- `&usb_dwc3`: `dr_mode = "otg"`, `usb-role-switch`,
  `role-switch-default-mode = "peripheral"` (по умолчанию — device, чтобы
  ADB/гаджет работали без CC-событий).
- `connector`: `power-role = "dual"`, `try-power-role = "sink"`,
  `data-role = "dual"`, `vbus-supply = <&smb1351_otg>`,
  `usb-role-switch = <&usb_dwc3>`, `pd-disable`.

### `drivers/power/supply/smb1351_charger.c`

Добавлен regulator `smb1351-otg` (`of_match = "regulator"`):

| Операция | Регистр |
|---|---|
| enable | `0x32 |= BIT(0)` |
| disable | `0x32 &= ~BIT(0)` |
| is_enabled | читает `0x32` |

`smb1351_apply_icl()` трогает только bit 1 (`CMD_CHG_EN_BIT`) через
read-modify-write, поэтому OTG-бит не сбрасывается.

### `drivers/usb/typec/wusb3801.c`

- `vbus-supply` берётся из **connector**-узла
  (`devm_of_regulator_get_optional(dev, to_of_node(connector), "vbus")`),
  как написано в binding; supply опционален.
- `role_sw = fwnode_usb_role_switch_get(connector)` — находит role-switch
  DWC3 по phandle `usb-role-switch = <&usb_dwc3>`.
- При смене partner:
  - `partner = SINK` (устройство) → включить `smb1351-otg`, `typec`
    source/host, DWC3 `USB_ROLE_HOST`;
  - `partner = SRC` (зарядка/ПК) → выключить boost, `typec` sink/device,
    DWC3 `USB_ROLE_DEVICE`;
  - отсоединение → `USB_ROLE_NONE` (DWC3 возвращается в default peripheral).

### `drivers/usb/dwc3/dwc3-qcom-legacy.c`

Добавлен `pre_set_role` callback (glue_ops) для DWC3 role-switch:

- device/default → `QSCRATCH_HS_PHY_CTRL |= UTMI_OTG_VBUS_VALID |
  SW_SESSVLD_SEL`, `QSCRATCH_SS_PHY_CTRL |= LANE0_PWR_PRESENT`;
- host → эти биты **сбрасываются**.

Без этого host-порт сбрасывал подключённое устройство каждые ~2 с: биты
`0x10100000` (HS) и `0x01000000` (SS) защёлкивались на probe в device-режиме
и оставались выставленными в host.

### Конфиг ядра (`kernel.config`)

- `CONFIG_USB_XHCI_HCD=y`, `CONFIG_USB_XHCI_PLATFORM=y` — без xHCI DWC3
  переключался в host, но USB-хост-контроллера не было;
- `CONFIG_USB_HID=y`, `CONFIG_HID_MULTITOUCH=y` — тач-контроллер дисплея
  (`class 03`) и multitouch.

## Проверено на железе (2026-12-03)

### sink/device (ПК)

```text
typec port0:
  data_role:  host [device]
  power_role: source [sink]
  port_type:  [dual] source sink
  preferred_role: sink
usb_role: device
regulator smb1351-otg: disabled
power_supply usb: online=1, battery: Charging
```

WUSB3801 `STAT (0x04) = 0x88` (VBUS + partner SRC), `port0-partner`
зарегистрирован, ADB и зарядка работают.

### host/OTG (USB-C тач-дисплей)

1. До подачи VBUS WUSB3801 отдаёт `STAT = 0x00`, CC-детекта нет. После
   включения boost (`0x32 |= BIT(0)`) — `STAT = 0x88` (чип по-прежнему
   ошибочно показывает partner SRC).
2. Вручную: `echo host > /sys/class/usb_role/4e00000.usb-role-switch/role`
   (для теста; в рабочем сценарии роль должен выставлять драйвер).
3. xHCI поднялся, устройство энумерировалось:

   ```text
   1a86:e2e3  wch.cn  USB2IIC_CTP_CONTROL
   usbhid → hid-multitouch
   input: wch.cn USB2IIC_CTP_CONTROL  →  /dev/input/event6
   ```

4. Касания реально приходят (2113 событий за 12 с):

   ```text
   BTN_TOUCH: 31
   ABS_MT_POSITION_X: 0..65535 (диапазон панели), Y: 0..2048
   ABS_MT_TRACKING_ID: несколько касаний
   ```

5. QSCRATCH проверен на финальном образе:

   | Режим | HS_PHY_CTRL | SS_PHY_CTRL |
   |---|---|---|
   | device | `0x10100000` | `0x01000000` |
   | host | `0x00000000` | `0x00000000` |

   Переключение `device → host → device` восстанавливает/сбрасывает биты
   автоматически (glue callback), без ручных poke'ов.

## Ограничения

- **Видео по Type-C невозможно**: у SM6225/платы нет DP alt-mode, дисплей
  не умеет передавать видео по Type-C. Type-C = питание + USB-тач. Для
  картинки нужен отдельный видео-вход (HDMI) — это не software gap.
- **Автоматический OTG не срабатывает**: WUSB3801 до подачи VBUS не видит
  партнёра (`0x00`), а после — ошибочно рапортует SRC (`0x88`), поэтому
  драйвер не включает boost сам. Для host-режима boost включается вручную
  (бит `0x32`), роль — через `usb_role`. Вендор лечит CC-квирк через
  `test_cc_patch` (TEST-регистры), в mainline не реализовано.
- **PD нет**: WUSB3801 — не PD-контроллер, поэтому `pd-disable`.
- **orientation = unknown**: чип не заполняет CC-биты в `STAT`.

## Ручной host-тест

```bash
# 0. собрать инструмент (i2cset в rootfs может отсутствовать):
#    aarch64-linux-gnu-gcc -static -O2 tools/i2ctool.c -o i2ctool

# 1. подать 5 В (SMB1351 OTG bit 0)
./i2ctool 3 0x55 w 0x32 0x03

# 2. перевести DWC3 в host
echo host > /sys/class/usb_role/4e00000.usb-role-switch/role

# 3. проверить
ls /sys/bus/usb/devices
dmesg | grep -i -E "wch|xhci|hid"
cat /proc/bus/input/devices

# назад
echo device > /sys/class/usb_role/4e00000.usb-role-switch/role
./i2ctool 3 0x55 w 0x32 0x02
```

## Грабли

- **Многобайтные чтения WUSB3801 через i2c-dev дают мусор** (регистры
  «съезжают»). Читать по одному регистру SMBus-byte: `0x04` — CC status,
  `0x05` — CTRL1. Именно из-за этого раньше казалось, что чип «не видит
  кабель».
- `role-switch-default-mode = "peripheral"` обязателен: без него DWC3 может
  стартовать в host и ADB пропадёт.
- PTY-сессии SSH могут подвиснуть после переключения ролей (logind/console),
  при этом `ssh -T` (без PTY) работает — для скриптов использовать `-T`.
