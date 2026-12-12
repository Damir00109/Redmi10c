# Worklog 2026-12-10 — Silead TA / only-TZ (индекс)

Все файлы — статический разбор (телефона нет). Источник TA:
`/tmp/opencode/ta/ta_rel.bin` (реконструкция `sileadta` из stock
`NON-HLOS.bin`, Thumb, адреса = смещения). Источник ядра:
`/tmp/opencode/boot_stock/Image` + `vmlinux-to-elf`.

| файл | что внутри |
|---|---|
| `2026-12-10-plan.md` | план/прогресс, дедлайн |
| `2026-12-10-power-spi.md` | питание/SPI: DT, вендорский `silead_fp`, INIT, QUP, IRQ |
| `2026-12-10-bringup-requirements.md` | сводка «что должен AP, что TA», рабочий сценарий |
| `2026-12-10-cmd-table.md` | карта команд TA (TBH), INIT/INIT2, storage, enroll/auth, HAL-флоу |
| `2026-12-10-template-extern.md` | шаблон: storage/extern/session-only |
| `2026-12-10-cfg-fields.md` | поля `UPDATE_CFG` (0x1a), исправленный off-by-one |
| `2026-12-10-cfg-gating.md` | гейтование полей 0x17..0x1C (`ci.misc_ctl.raw[0]` bit28, legacy-индексы) |
| `2026-12-10-camera-vcm.md` | AF-мотор GT9764: как работает, вендорский Chromatix, mainline `dw9768`, почему NACK |
| `2026-12-10-auth-result.md` | коды auth, notify, что отдавать клиенту |
| `2026-12-10-next-tests.md` | что проверить на живом телефоне |
| `ta_cfg_pkg.py` | сборка пакета `UPDATE_CFG` |

## Ключевые выводы (TL;DR)

1. **Питание/SPI**: AP даёт `pm6125_l9` + gpio100/104 + IRQ gpio83;
   TA владеет QUP SE5 (`qsee_spi_*`). AP не включает `spi5`.
2. **Точные INIT-значения** (stock): mode 0, bits 8, delay 100,
   speed 0x493e00 (4.8 МГц), dev `/dev/spidev0.0`, dev_id 6,
   reserve 0x4000, reg 0, ta `sileadta`. Аргументы TA:
   `(0x80064, 0x493e00, 0x64000, 0)`.
3. **`-1007`** = `fp_impl_init2` при `*0x15d240 == NULL` (INIT не
   поднял config/SPI), а не «неверный delay».
4. **Session-only работает статически**: `0x09 ENROLL_END(status=0,id)`
   → `silfp_algo_enroll_end` → `list_add` в auth-список
   (`+0x84/+0xac`), который читает `silfp_algo_auth`.
   Нельзя: `0x1d` перед `0x09` (HAL тогда шлёт status=-1), `0x11`
   между enroll и auth, повторный LOAD/UNLOAD.
5. **Persistent/extern**: storage-методы — заглушки (`0x1d=-1032`,
   `0x1c` no-op при style==0); extern требует plaintext-шаблон.
6. **Поля `0x1a`**: пороги — `0x64000007/08`, extern —
   `0x6400000F` (ранние записи были на 1 меньше).
7. **Auth-коды**: -1021/-1022/-1023 по двум метрикам и порогам,
   -1031 — нет матча/шаблона. В ответе `0x05`: `rx[0]` = id
   совпавшего шаблона (0 при mismatch), `rx[4]` = статус.
