# Порядок включения камерных рельсов (Android) и разработка 2026-12-11

## Что снято

Логгер: `regulator_summary` диффится каждые 50 мс + `dmesg` с
`cam_utils.debug_mdl=0xC020` (CCI trace) и логами WL2866D.
`/sys/kernel/debug/gpio` **не читать** — vendor-ядро падает/ребутится
на этом файле (проверено дважды).

### Задняя камера (Android, t от boot)

| t, с | событие |
|---|---|
| 102.0749 | WL2866D: read 0x0e=0, write **0x02=0x8f** (discharge), gpio54 (IOV) high |
| 102.0753 | read 0x04=0x4b (DVDD2 1.05 В), write **0x0e=0x02** → DVDD2 on |
| 102.0869 | read 0x0e=0x02, write **0x02=0x8f**, read 0x06=0x80 (AVDD2 2.8 В), write **0x0e=0x0a** → AVDD2 on |
| 102.1000 | `cam_clk` (regulator.2) |
| 102.1336 | actuator0: `cam_vaf-supply` **не найден → dummy regulator** |
| 102.210  | `gcc_camss_top_gdsc` 0→5, consumer `cam-sensor0` |
| 102.440  | CSIPHY0: 880 мВ, затем 1200 мВ |

### Передняя камера

| t, с | событие |
|---|---|
| 106.233 | задняя off (0x0e=0x0a→0, 0x0e=0x02→0) |
| 106.345 | read 0x05=0x80 (AVDD1 2.8 В), write **0x0e=0x04** |
| 106.353 | read 0x03=0x64 (DVDD1 1.2 В), write **0x0e=0x05** |
| 106.361 | `cam_clk` (sensor1) |
| 106.480 | `gcc_camss_top_gdsc` → `cam-sensor1` |
| 106.680 | CSIPHY2: 880/1200 мВ |

Вывод: вендор включает WL2866D **по каналам** (0x0e — битовая маска:
bit0 DVDD1 1.2, bit1 DVDD2 1.05, bit2 AVDD1 2.8, bit3 AVDD2 2.8) и
делает **discharge 0x02=0x8f** перед каждым включением. `cam_vaf` —
dummy, т.е. GPIO102 камерным стеком не управляется (поднят с загрузки).

## Разработка (mainline, fp-ядро)

1. `wl2866d` DT `inits` приведены к вендорской последовательности:
   `0x02=0x8f, 0x04=0x4b, 0x0e=0x02, 0x02=0x8f, 0x06=0x80, 0x0e=0x0a,
   0x02=0x8f, 0x03=0x64, 0x0e=0x0b, 0x02=0x8f, 0x05=0x80, 0x0e=0x0f`.
2. VCM `dw9768` получил `dongwoon,aac-timing = <0x6f>` и
   `dongwoon,clock-presc = <0>` (вендорские 0x07=0x6f, 0x06=0x40).
3. `cam_vaf` переведён в `regulator-always-on`/`regulator-boot-on`:
   GPIO102 high с загрузки, как в Android (там regulator dummy).

## Результат

- WL2866D sequence + VCM init: VCM 0x0c **всё ещё NACK** при
  стримящейся задней камере (сенсор 0x10 ACK, gpio102 high).
- Проверяется вариант «VAF всегда включён с загрузки» — гипотеза, что
  VCM нужен VDD до VDDIO/MCLK; результат будет ниже.
