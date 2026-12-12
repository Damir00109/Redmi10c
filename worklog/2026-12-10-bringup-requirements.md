# Silead: требования к bring-up для схемы «only-TZ»

Дата: 2026-12-10. Сводка по питанию/SPI и по тому, что должен сделать
AP, что — TA. Все адреса TA — смещения в `ta_rel.bin` (Thumb);
адреса ядра — stock `Image` (KASLR-base `ffffff8008080000`).

## 1. Разделение ответственности

| Что | Кто делает | Где |
|---|---|---|
| LDO `pm6125_l9` (1.8–2.0 В, always-on HPM) | AP | DT `avdd/vddio-supply` |
| `avdd-gpios` gpio100, `rst-gpios` gpio104 | AP | `silead_fp.c` + DT |
| IRQ gpio83 | AP | `silead_fp.c` (`gpiod_to_irq`) |
| QUP SE5 `spi@4a94000`, пины gpio14–17 (LPASS island) | **TEE/TA** | `qsee_spi_*` |
| Регистры сенсора, кадры, enroll/auth | TA `sileadta` | команды 0x02/0x04..0x09 |
| Матчинг шаблонов | TA (`silfp_algo_auth`) | 0x185a0 |

AP **не** должен: включать `spi5`/`geni-spi` на SE5, трогать
gpio14–17, делать `spi_transfer` к сенсору. Probe `geni-spi` на SE5
вешает SoC (регистровый блок закрыт для non-secure).

## 2. Точные значения для AP → TA

### 2.1. `SIFP_IOC_INIT` (вендор, снято из stock `Image`)

```
mode   = 0
bits   = 8
delay  = 100
speed  = DT spi-max-frequency = 0x00493e00 (4.8 МГц)
dev    = "/dev/spidev0.0"       (строка; TA не валидирует)
nl_id  = 0
dev_id = DT qcom,qup-id = 6
reserve= 0x4000
reg    = 0
ta     = "sileadta"
```

Аргументы команды TA `0x0e INIT`:

```
a0 = delay | ((bits | (mode << 8)) << 16) = 0x00080064
a1 = speed                               = 0x00493e00
a2 = reserve | (dev_id << 16)            = 0x00064000
a3 = reg                                 = 0
```

Порядок: `0x20 SET_SPI_DEV` (строка) → `0x0e INIT` → `0x1b INIT2`
(config). `0x0e` открывает SPI (`qsee_spi_open`) и создаёт config
(`*0x15d240`); `0x1b` без config вернёт `-1007`.

### 2.2. GPIO (вендор)

```
avdd  gpio100: gpiod_direction_output_raw(desc, 1)
vddio gpio100 (если задан): raw 1
rst   gpio104: raw 1
irq   gpio83 : input, request_threaded_irq(flags=IRQF_TRIGGER_RISING),
               затем irq_set_irq_wake(irq, 1)
```

`hw_reset`: rst raw 0 → (если irq-gpio задан) irq raw 1 → 5 мс →
rst raw 1 → irq raw 0 → 3 мс.
`pwdn`: то же самое (power-cycle через reset+IRQ, без рельсов).

Mainline сейчас: reset/IRQ без IRQ-пульса, IRQ `EDGE_BOTH`.
Полярность avdd не важна: вендор пишет raw 1, mainline с
`GPIO_ACTIVE_HIGH` даёт raw 1.

## 3. Минимальный рабочий сценарий (only-TZ, session-only)

Один процесс, один инстанс TA (без UNLOAD):

```
0x20 "silead_spi" (или "/dev/spidev0.0")
0x0e INIT(0x80064, 0x493e00, 0x64000, 0)
0x1b INIT2(config)                  -> status 0 (не -1007)
0x07 ENROLL_START(0)
  loop: 0x02 capture -> 0x08 step    -> до прогресса 100
0x09 ENROLL_END(status=0, id)        -> кладёт шаблон в RAM auth-список
0x04 AUTH_START
0x02 capture
0x05 AUTH_STEP                       -> -1023 (порог) / >=0 (match), НЕ -1031
```

Запрещено между enroll и auth: `0x11 LOAD_USER_DB` (освобождает
auth-список), повторный LOAD/UNLOAD (обнуляет `.bss` TA).

## 4. Что закрыто / что осталось

Закрыто статикой:
- модель «TA владеет QUP» подтверждена: TA импортирует
  `qsee_spi_open/write/full_duplex/close`, AP SPI не нужен;
- точные INIT-значения вендора и причина `-1007`;
- `ENROLL_END` добавляет шаблон в auth-список → session-only возможен;
- persistent storage — заглушки, `0x1d` = `-1032`, `0x1c` = no-op;
- `0x57 TEST_DUMP_DATA` дампит **кадр**, не шаблон (`fp_impl_img_dump`
  + `fp_util_encrypt_dump_img`), plaintext-шаблон так не достать.

Требует живого теста:
- session-only: `-1023`/match вместо `-1031` в одном процессе;
- l9 = 1.8 В, gpio100/104 уровни, IRQ только по касанию;
- отсутствие probe `spi5`/SE5 и IRQ 332 у Linux;
- стабильность `0x38` (ESD) и `0x02` после холодного старта/resume.

## 5. Риски

1. `geni-spi` на SE5 — hang SoC; не включать.
2. gpio14–17 — LPASS-island; чтение AP-TLMM = reset SoC.
3. `0x11`/UNLOAD между enroll и auth убивают session-only.
4. `-1026` (SPI timeout) / `-1035` (ESD latch) = линк/питание,
   не шаблон.
5. `fastboot boot` маскирует cold-boot проблемы USB/питания —
   проверять холодным стартом.
