# Silead TA: как устроен матчинг и что дальше (ветка feature/fingerprint)

Дата: 2026-12-09. Ветка: `feature/fingerprint` (экспериментальная).
В `v7.3.0` этих инструментов и драйверов нет.

## Что сдамплено

| Объект | Где | Размер |
|---|---|---|
| TA `sileadta` | `modem_a` (vfat, `/image/sileadta.mdt` + `.b00…b07`) | 1.6 МБ кода |
| TZ-ядро `tz_a` | `/dev/disk/by-partlabel/tz_a` | 4 МБ |

TZ-ядро матчинг не содержит — он в TA. TA stripped, код ARM/Thumb вперемешку
с таблицами строк.

## Строки алгоритма внутри TA

- качество/покрытие: `CalculateCoverage`, `coverage_threshold`,
  `enroll_coverage_threshold`, `_algo_get_image_quality`, `hg_coverage`;
- подготовка кадра: `_algo_image_cut`, `_algo_base_img_judge`,
  `_algo_set_fp_image`;
- признаки/искажения: `FFT-BeforeDist`, `Anti-Distort`, `Dump Feature`,
  `fingerRegionBaseMatch`;
- решение: `identify_th=%d,%d,%d,%d`, `update_th`, `auth_fusion_quality_thr`,
  `enroll_quality_threshold`, `Fingerprint match result array are:`;
- тестовые точки: `_algo_test_auth_image`, `_algo_test_enroll_image`,
  `TEST_SEND_GP_IMG`, `TEST_GET_IMG_INFO`.

Вывод: TA — не корреляция двух картинок, а feature-based алгоритм с ROI,
оценкой качества/покрытия, FFT-дисторсией и порогами `identify_th`.

## Live-кадр (уже работает)

HAL-клиент включает вендорский debug dump:
`silfp_impl_set_capture_dump_flag(4)` → после захвата HAL заполняет
глобалы `+0x64758` (ptr), `+0x64760` (bits), `+0x64768/6c` (w/h).
`tools/hal-port/authcall.c` читает их через `/proc/self/mem` (нужна маска
TBI top-byte), сохраняет `halN.raw`. Второй буфер `skt` — тот же кадр в
BMP 64×64 (проверено: пиксели совпадают).

Кадр: 64×64, 8 бит, реальные гребни (доминирующая частота/фаза меняется
между пальцами; спектры «своего» ближе).

## Матчер на AP (экспериментальный)

- `fp-match.py`: enrollment из N кадров (`--count 8`), карта в `.npz`,
  verify по нескольким пробам.
- Варианты обработки проверены: band-pass усиливает периодику и даёт
  false accept, raw/контраст лучше. Текущий режим — raw NCC, порог 0.28.
- На сохранённых кадрах: свой палец 0.35–0.44, «другой» 0.12–0.20;
  но на живых прогонах встречаются пересечения (0.32 у чужого).

## Следующий шаг

Использовать **тестовый путь TA** (`TEST_SEND_GP_IMG` /
`_algo_test_auth_image`): подать два кадра с AP и получить решение
вендорского алгоритма без TEE-storage. Для этого нужно найти opcode и
формат буфера; строки и дизасм — в `/tmp/opencode/ta/` (ta.bin,
ta_full.dis).
