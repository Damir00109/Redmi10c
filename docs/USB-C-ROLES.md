# USB-C roles / OTG на Redmi 10C (SM6225)

Состояние на 2026-12-03. Порт переведён в **DRP + Try.SNK**; sink/device
проверен на живом устройстве, **host/OTG реализован, но не тестировался** —
под рукой не было USB-C OTG-устройства.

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
  ADB/гаджет работали даже без CC-событий).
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

- `vbus-supply` теперь берётся из **connector**-узла
  (`devm_of_regulator_get_optional(dev, to_of_node(connector), "vbus")`),
  как написано в binding; supply опционален.
- `role_sw = fwnode_usb_role_switch_get(connector)` — находит role-switch
  DWC3 по phandle `usb-role-switch = <&usb_dwc3>`.
- При смене partner:
  - `partner = SINK` (подключено устройство) → включить `smb1351-otg`,
    `typec` source/host, DWC3 `USB_ROLE_HOST`;
  - `partner = SRC` (зарядка/ПК) → выключить boost, `typec` sink/device,
    DWC3 `USB_ROLE_DEVICE`;
  - отсоединение → `USB_ROLE_NONE` (DWC3 возвращается в default peripheral).

## Проверено (2026-12-03, Linux 7.3.0-dirty, зарядка/ПК через USB-C)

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

- WUSB3801 `STAT (0x04) = 0x88` — VBUS detected + partner SRC.
- `port0-partner` зарегистрирован.
- ADB и зарядка работают, Wi-Fi ассоциируется, регрессий нет.

## Не проверено

**Host/OTG.** Нет USB-C OTG-переходника/устройства. Ожидаемое поведение при
подключении устройства (Rd на CC):

1. WUSB3801 видит `partner = SINK`, `hw_update()` включает `smb1351-otg`
   (SMB1351 поднимает 5 В на VBUS);
2. `usb_role_switch_set_role(USB_ROLE_HOST)`;
3. DWC3 переходит в host, устройство энумерируется (`dmesg`, `lsusb`).

Если при проверке host не заработает — смотреть по порядку: `dmesg` на
`smb1351-otg`/`wusb3801`, `cat /sys/class/usb_role/*/role`, `typec port0`
(`data_role`/`power_role`), напряжение VBUS (boost SMB1351).

## Грабли

- **Многобайтные чтения WUSB3801 через i2c-dev дают мусор** (регистры
  «съезжают»). Читать по одному регистру SMBus-byte: `0x04` — CC status,
  `0x05` — CTRL1. Именно из-за этого раньше казалось, что чип «не видит
  кабель».
- `orientation` остаётся `unknown`: чип не заполняет CC-биты в `STAT`.
  Стоковый драйвер для этого делает вендорский `test_cc_patch`
  (запись TEST-регистров `0x08`/`0x0F`, чтение `0x06`, бит 6). В mainline
  не реализовано — на роли не влияет.
- PD нет: WUSB3801 — не PD-контроллер, поэтому `pd-disable`.
- `role-switch-default-mode = "peripheral"` обязателен: без него DWC3 может
  стартовать в host и ADB пропадёт.
