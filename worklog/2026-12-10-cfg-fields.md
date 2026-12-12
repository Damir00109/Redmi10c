# UPDATE_CFG (0x1a): поля конфига (исправлено 2026-12-10)

Пакет:

```
u32 total_len
u32 magic = 0x511EADCF
records:
  u32 rec_size = 12 + plen
  u32 field_id
  u32 plen
  u8  data[plen]
```

Для всех полей ниже TA требует `plen == 4` (проверка `cmp r11,#4`
в каждой ветке); значение читается как u32 и пишется в cfg с
указанным размером (b/h/w).

## 1. Диспетчер полей

`silfp_cfg_update` (0x28a38):

```
id <= 0x800000        -> switch по (id - 0x800001), 24 ветки
id <= 0x64000000      -> id - 0x64000001, switch [0..0x1f]
id <= 0x66800000      -> id - 0x66800001, switch [0..0xb]
иначе                 -> другие диапазоны
```

Таблица для `0x64000001..0x64000020` — TBH @0x28b70 (база 0x28b74).

## 2. Полная карта полей `0x64000000` (по дизасму)

Имена взяты из строк `pcfgs->pb.threshold.*`, которые TA печатает
в error-ветках `silfp_cfg_chip_upd_parse` (по одной на поле).

| field_id | cfg offset | тип | имя (`pcfgs->pb.threshold.*`) |
|---|---|---|---|
| 0x64000001 | +0x18c | u8 | `alg_select` |
| 0x64000002 | +0x18d | u8 | `enrol_num` |
| 0x64000003 | +0x18e | u16 | `max_templates_num` |
| 0x64000004 | +0x190 | u32 | `templates_size` (max tpl) |
| 0x64000005 | +0x19c | u16 | `enroll_quality_threshold` |
| 0x64000006 | +0x19e | u16 | `enroll_coverage_threshold` |
| **0x64000007** | **+0x1a0** | u8 | **`quality_threshold`** |
| **0x64000008** | **+0x1a1** | u8 | **`coverage_threshold`** |
| 0x64000009 | +0x1a2 | u16 | `skin_threshold` |
| 0x6400000A | +0x1a4 | u16 | `artificial_threshold` |
| 0x6400000B | +0x1a6 | u16 | `samearea_detect` |
| 0x6400000C | +0x1aa | u16 | `samearea_dist` |
| 0x6400000D | +0x1ac | u16 | `samearea_start` |
| 0x6400000E | +0x1b2 | u16 | `dy_fast` |
| **0x6400000F** | **+0x1b4** | u32 | **`segment`** (bit0 = extern) |
| 0x64000010 | +0x1b8 | u32 | `water_finger_detect` |
| 0x64000011 | +0x1bc | u32 | `shake_coe` |
| 0x64000012 | +0x1c0 | u32 | `noise_coe` |
| 0x64000013 | +0x1c4 | u32 | `gray_prec` |
| 0x64000014 | +0x1c8 | u32 | `water_detect_threshold` |
| 0x64000015 | +0x1cc | u16 | `fail_threshold` |
| 0x64000016 | +0x1ce | u8 | `spd_flag` |
| 0x64000017..1C | +0x194/+0x198/+0x1a8/+0x1d0/+0x1d2/+0x1d4 | — | гейт `ci.misc_ctl.raw[0]` bit28; OFF → значение превращается в индекс по таблице 1…1e9 (см. `2026-12-10-cfg-gating.md`) |
| 0x6400001D | +0x1d6 | u32 | `samearea_mask` |
| 0x6400001E | +0x1cf | u8 | `reserved8` |
| 0x6400001F | +0x1ae | u16 | `samearea_check_once_num` |
| 0x64000020 | +0x1b0 | u16 | `samearea_check_num_total` |

Примечание: порядок field_id после 0x16 не совпадает с порядком
объявления в структуре (0x17..0x1C — отдельная группа с гейтом),
поэтому 0x1D..0x20 сопоставлены по именам из их error-веток, а
0x17..0x1C оставлены без имён.

## 3. Что было неверно раньше (off-by-one)

В записях от 2026-12-10 (ранняя сессия) поля были сдвинуты на 1:

| было | правильно |
|---|---|
| `0x64000006 -> +0x1a0` | `0x64000007 -> +0x1a0` |
| `0x64000007 -> +0x1a1` | `0x64000008 -> +0x1a1` |
| `0x6400000E -> +0x1b4` | `0x6400000F -> +0x1b4` |

Причина: индекс в TBH = `field_id - 0x64000001`, а не
`field_id - 0x64000000`. Проверено по дизасму ветки
`mvn r1,#0x64000000; add r0,r1` (это `field_id - 0x64000001`).

**Следствие для живого теста:** пакет с полями 06/07 обнулял
`cfg+0x19e` (u16) и `cfg+0x1a0` (u8), оставляя порог `+0x1a1`
нетронутым — поэтому auth мог оставаться `-1022/-1023`.
Правильный пакет: **07 = 0, 08 = 0** (и `0x0F = 1` для extern).

## 4. Точные коды auth (из `fp_impl_auth_step` 0xa878)

```
quality  = byte[cfg+0x1a0]   (field 0x64000007)
coverage = byte[cfg+0x1a1]   (field 0x64000008)
m1 (coverage-метрика) = [sp+0xc]  -> сравнивается с coverage
m2 (quality-метрика)  = [sp+0x8]  -> сравнивается с quality
```

| условие | код |
|---|---|
| m1 < coverage и m2 < quality | `-1023` (обе) |
| m1 < coverage, m2 >= quality | `-1022` (coverage) |
| m1 >= coverage, m2 < quality | `-1021` (quality) |
| обе в норме, но матча нет | `-1031` |
| обе в норме, совпадение | `>= 0` |

(В коде: `0xfc01=-1023`, `0xfc02=-1022`, `mvn #0x3fc=-1021`,
`0xfbf9=-1031`.) Какая из выходных метрик `silfp_algo_auth` —
«quality», а какая «coverage», по дизасму не однозначно; имена
порогов — из error-строк (см. §2).

## 5. Имена полей конфига (строки TA)

В TA есть таблица имён `pcfgs->...` (0x10d9xx–0x10e7xx) — это
`cfg_dump`/`silfp_cfg_chip_upd_parse`. Полезные имена:

```
pcfgs->pb.threshold.quality_threshold
pcfgs->pb.threshold.coverage_threshold
pcfgs->pb.threshold.enroll_quality_threshold
pcfgs->mmi.templates_size        (вероятно cfg+0x190)
pcfgs->mmi.storage_interval
pcfgs->ci.enroll_loop / enroll_skip
pcfgs->pp.quality_thr / quality_cut
pcfgs->nav.* / aec.* / ft.* / ci.*
```

Логи в TA обфусцированы (`qsee_cipher_decrypt` перед каждым
`silfp_log_dump`), поэтому точное сопоставление «field_id → имя»
по error-веткам требует отдельного разбора. Функционально важные
поля (пороги, extern, max tpl) уже подтверждены по коду.
