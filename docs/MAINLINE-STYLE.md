# Приведение кода к mainline-оформлению

Дата: 2026-12-09. Ветка: `v7.3.0`. База: Linux 7.3 + `kernel.patch`.

## Что сделано

Единый проход по всем файлам, которые добавляет или меняет `kernel.patch`
(23 194 строки диффа):

- **clang-format по kernel-стилю** (`out/src/linux/.clang-format`, `UseTab:
  Always`, `IndentWidth: 8`, `ColumnLimit: 80`) для наших драйверов и
  вендорского `fts_spi`: отступы, переносы, выравнивание аргументов.
- **SPDX-заголовки** (`GPL-2.0-only`) во все новые `.c/.h`; `MODULE_LICENSE`
  приведён к `"GPL"`.
- **checkpatch**: разобраны все ERROR и WARNING —
  - убраны лишние `{}` у однострочных веток, `else` после `return`/`break`;
  - комментарии приведены к `/*`, ` *`, ` */` (включая вендорские баннеры);
  - `msleep(<20)` → `usleep_range()`;
  - `sscanf` → `kstrtoint`, `kfree(NULL)`-проверки убраны;
  - `DEVICE_ATTR` → `DEVICE_ATTR_RW`, функции переименованы по имени атрибута;
  - убраны мёртвые блоки (`LCT_TP_USB_PLUGIN=0`, закомментированный код),
    `sizeof(a)/sizeof(a[0])` → `ARRAY_SIZE()`, лишние приведения `kzalloc`;
  - `printk` в макросах → `pr_debug/pr_info/pr_err`, `no_printk` в
    выключенной ветке;
  - выровнены `qcom,protection-domain`, списки клоков и `reg` в DT.
- **Структура**:
  - `PINGROUP()` в `pinctrl-khaje.c` больше не принимает неиспользуемые
    `wake_off, bit` (113 вызовов);
  - Kconfig-записи (`TOUCHSCREEN_FTS_SPI`, `DRM_PANEL_XINLI_FT8006S`,
    `PINCTRL_KHAJE`, `CHARGER_SMB1351`, `FUEL_GAUGE_SH366101`) получили
    полноценный help и `depends on OF` где нужно;
  - исправлен реальный дефект в `net/nfc/nci/core.c` (тело
    `if (!ndev->ops->rf_select_iface)` было без отступа);
  - удалён неиспользуемый `include/firmware/fw_sample.h` и мёртвый typedef.

## Текущий статус checkpatch

```
$ tools/check-style.sh
total: 0 errors, 2 warnings, 369 checks, 23194 lines checked
```

Два оставшихся WARNING — не код, а политика разбиения серии:
`DT binding docs and includes should be a separate patch` (в моно-патче
`kernel.patch` невозможно вынести `include/dt-bindings/sound/qcom,q6voice.h`
в отдельный патч).

369 CHECK — это `--strict`-замечания (в основном в вендорском `fts_spi`:
CamelCase из прошивки Focaltech, длинные строки таблиц прошивки, макросы
`ARRAY_SIZE`). Они не блокируют mainline-подобное оформление и не являются
ERROR/WARNING; переименование полей вендорских структур сделало бы
невозможным сравнение с исходниками вендора.

## Как проверить

```bash
tools/check-style.sh            # сводка по kernel.patch
tools/check-style.sh --file drivers/misc/smb1351_charger.c
```

Скрипт использует `scripts/checkpatch.pl` из `out/src/linux` (Linux 7.3) и
`--strict --ignore FILE_PATH_CHANGES`.

## Ограничения

- `drivers/input/touchscreen/fts_spi/` — производный от вендорского
  FocalTech-драйвера; форматирование и SPDX приведены к kernel-стилю, но
  имена полей/структур оставлены вендорскими (CamelCase) осознанно.
- DT-bindings (YAML) для новых устройств пока не добавлены: это следующий
  шаг для реальной отправки в upstream. Список compatibles:
  `sil,silead_fp`, `focaltech,fts`, `xinli,ft8006s`, `samsung,s5kjn1`,
  `ovti,ov02b1b`, `silergy,smb1351`, `sinowealth,sh366101`,
  `awinic,aw87xxx`, `foursemi,fs1599`, `willsemi,wl2866d`.
