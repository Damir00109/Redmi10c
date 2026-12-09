# Vendor Silead HAL port — bionic runtime + client

Цель: запустить vendor HAL (`fingerprint.silead.default.so` +
`libsl_fp_impl.so`) на mainline-ядре, чтобы получить его storage/REE
слой (TA `fp_storage_normal_style()==0` в нашей сессии — см.
`docs/FINGERPRINT-STORAGE-PORT.md`).

## Статус (2026-12-06)

Работает:

- bionic-chroot собран из LOS-дерева (`linker64`, `libc/libm/libdl`,
  `libc++.so`, `liblog/libutils/libcutils/libhardware/libion/libbase`);
- `hello2` в chroot делает `dlopen("libsl_fp_impl.so")` и резолвит
  `silfp_finger_init`;
- `initcall` вызывает `silfp_finger_init()` → **`-1009 TA_OPEN_FAILED`**
  (историческое; см. «Итог 2026-12-06» ниже — сейчас `0`).

Почему `-1009`: `qsee_open_handle` (`libsl_fp_impl.so` @0x457f0)
`dlopen`-ит **`libQSEEComAPI.so`** и резолвит:

```
QSEECom_start_app / start_app_V2 / shutdown_app
QSEECom_send_cmd / send_modified_cmd / send_modified_cmd_64
QSEECom_register_listener / unregister_listener / receive_req / send_resp
QSEECom_set_bandwidth / load_external_elf / unload_external_elf
QSEECom_app_load_query / get_app_info
```

В mainline нет `/dev/qseecom` (downstream ABI). Следующий шаг —
подменить `libQSEEComAPI.so` на bionic-шим поверх `/dev/qseecom-fp`
(`QSEECOM_FP_IOCTL_LOAD/SEND/SEND_MOD`), либо портировать
`kernel_sm6225/drivers/misc/qseecom.c`.

## Сборка chroot

```sh
LOS=/mnt/931/LIneageOS/los24 ./make-bionic-root.sh
# -> /tmp/opencode/bionicroot
```

Затем на устройстве (Ubuntu/Linux):

```sh
adb push /tmp/opencode/bionicroot.tar /tmp/
adb shell 'cd /tmp && rm -rf bionicroot && tar xf bionicroot.tar && \
  for d in dev sys proc; do mount --bind /$d bionicroot/$d; done'
adb shell 'chroot /tmp/bionicroot /system/bin/linker64 /initcall'
```

## Клиент

`hello2.c` — dlopen + dlsym. `initcall.c` — вызов `silfp_finger_init()`.
Сборка (`build-client.sh`) использует prebuilt clang LOS и CRT-объекты
`crtbegin_dynamic.o`/`crtend_android.o` из `out/soong`.

## Известный нюанс

`libc++.so` в `$FOG/system/lib64` — настоящий ELF; в runtime-apex это
симлинк. При сборке root'а копировать нужно real-file (`cp -L`, после
удаления dangling-симлинка).

## Init TA (для сравнения)

`ta-load` теперь шлёт vendor-exact:

- `0x20 SET_SPI_DEV`: строка `g_init.dev` (`"silead_spi"`), длина `strlen`;
- `0x0e INIT`: `a0 = delay | ((bits | mode<<8) << 16)`, `a1 = speed`,
  `a2 = reserve | (dev_id << 16)`, `a3 = reg` — для нашего DT это
  `(0x80064, 4800000, 0x64000, 0)`.

Storage-флаг от этого не меняется (REE/keymaster).

## QSEECom ABI, найденный в vendor-библиотеках

`qsee_open_handle` (`libsl_fp_impl.so` @0x457f0) делает
`dlopen("libQSEEComAPI.so")` и `dlsym` (смещения в его ctx):

| +off | функция |
|---|---|
| 8  | QSEECom_start_app |
| 16 | QSEECom_shutdown_app |
| 24 | QSEECom_load_external_elf |
| 32 | QSEECom_unload_external_elf |
| 40 | QSEECom_register_listener |
| 48 | QSEECom_unregister_listener |
| 56 | QSEECom_send_cmd |
| 64 | QSEECom_send_modified_cmd |
| 72 | QSEECom_receive_req |
| 80 | QSEECom_send_resp |
| 88 | QSEECom_set_bandwidth |
| 96 | QSEECom_app_load_query |
| 104| QSEECom_get_app_info |
| 112| QSEECom_send_modified_cmd_64 |
| 120| QSEECom_start_app_V2 |

`struct QSEECom_handle` (0x28 Б, из `libQSEEComAPI.so`):

```
+0   void *sb_vaddr
+8   u32   sb_size
+16  int   qseecom_fd
+28  u32   version
```

Offset 0/8 используются в `QSEECom_send_cmd` (@0x6924) для проверки
диапазона и в `__QSEECom_send_modified_cmd` (@0x6b84).

Modified-op HAL: `silfp_qsee_send_modified_command_to_tz_with_ion`
@0x451e4; использует `[ctx+136]` (alloc) и `[ctx+152]` (send callback),
а send callback — это как раз resolved `QSEECom_send_modified_cmd` /
`silfp_ext_qsee_*`. Поэтому шим должен либо реализовать публичный API
целиком (с ION/mm), либо (предпочтительно) дать kernel `/dev/qseecom`
с downstream ioctl'ами, чтобы vendor `libQSEEComAPI.so` работал
без изменений.

## Статус 2026-12-06 (продолжение)

Собраны userspace-шимы:

- `ion_shim.c` → `libion.so` (memfd вместо `/dev/ion`);
- `qseecom_shim.c` → `libQSEEComAPI.so` (start_app/LOAD, SEND, SEND_MOD на
  `/dev/qseecom-fp`, handle layout +0 sb_vaddr/+8 sb_size/+16 fd);
- `ioctl_shim.c` — попытка перехватить ION ioctl (в bionic не сработала
  из-за версионирования; см. ниже);
- `liblog_shim.c` — WIP: печать HAL-логов в stderr (нужны все
  `__android_log_*` символы `libbase`, не закончено).

Результат `initcall` в chroot:

```
start_app ... app_id=NNN
SEND_MOD 0x59 (init op, dlen 8)
SEND     0x1f
SEND_MOD 0x20 (dev string "silead_spi", dlen 10)
SEND     0x0e (INIT, rsp: 6135a080 6135a080 80000000 1)
SEND_MOD 0x59 (cfg, dlen 61440)
SEND_MOD 0x1b (INIT2, dlen 9, rsp: 00200038 ...)
SEND     0x50 (GET_VERSIONS, rsp: 000f4638 000001ff)
silfp_finger_init() = -1013 (TA_OP_FAILED)
```

То есть HAL реально общается с TA через шим; остаётся HAL-side проверка
`-1013`. Команды `0x1013`/`0x1005`/`0x39`/`0x0d` после `0x50` ещё не
доходят.

### Обязательный хак в chroot

`libsl_fp_impl.so` в своей внутренней ION-аллокации делает
`ioctl(fd, 0x62004008, ...)` на memfd. В bionic `ioctl@LIBC` не
перехватывается пользовательским `ioctl@@LIBC` из executable. Обход:
пропатчить вызов `bl ioctl@plt` по **file offset 0x3f6c4** (vaddr
0x466c4) на `mov w0,#0` (`00 00 80 52`). После этого init-команды
идут (до этого был `-1011 SHARED_ALLOC_FAILED`).

## Итог 2026-12-06: HAL полностью работает до TA-auth

`silfp_finger_init()` → **0**. Найдены и исправлены три причины `-1013`:

1. **sb-семантика vendor `libQSEEComAPI`.** `_ca_send_modified_command`
   (HAL @0x45340) после вызова проверяет `sb[1]`: вендорская библиотека
   **обнуляет sb после каждой команды** (`memset(sb,0,sb_size)` в
   `QSEECom_send_cmd`/`send_modified_cmd`) и держит
   `handle->sb_size = requested + 0x80` (TZ version >= 0x14), при
   странично-выровненном маппинге. Наш шим оставлял в `sb[1]`
   физический адрес ION-буфера → HAL печатал `Error on TZ` и возвращал
   `-1013 TA_OP_FAILED`. Теперь шим повторяет вендорскую семантику.
2. **Один `app_id` на все TA.** HAL грузит ещё `keymaster64`/`keymaster`
   через тот же `libQSEEComAPI`; глобальный `app_id` перетирался, и
   Silead-команды уходили в keymaster. Теперь `app_id` — поле handle.
3. **kernel AP-side.** Вендорский poll-режим (`nl_id=0`) читает события
   из `/dev/silead_fp` (`read()` 1 байт), которого у mainline-драйвера
   не было. Добавлены: очередь событий, `.read()` (IRQ → `1`),
   `.write()` (инжектор события для отладки) и ioctl'ы
   `SCR_STATUS/GET_VER/SET_KMAP/ACQ_SPI/RLS_SPI/PKG_SIZE/DBG_LEVEL/`
   `WAKELOCK/PROC_NODE/SET_FEATURE/KEY_EVENT/DEBUG`.

Проверенный цикл (`tools/hal-port/authcall.c`, один реальный тап):

```
init=0
set_active_group(0, "/data/vendor_de/0/fpdata") = 0
  SEND_MOD 0x11 LOAD_USER_DB (dlen 24 — путь)      rsp[4]=0
  SEND_MOD 0x1c LOAD_TEMPLATE (dlen 2 — id)        rsp[4]=0
auth=0
  (тап)
  SEND 0x38                                       rsp[4]=4  (finger down)
  SEND 0x02 CAPTURE                               rsp[4]=0  (кадр снят)
  SEND 0x05 AUTH_STEP                             rsp[4]=-1023
```

То есть HAL-часть (QSEECom, ION, dev, worker, notify) исправна:
захват кадра через TA проходит. `AUTH_STEP -1023` — тот же
TA-storage-блокер, что и в `ta-load`: `0x1c` в этой сессии TA —
успешный no-op, база шаблонов в TA недоступна
(`fp_storage_normal_style()==0`). Подробности и что осталось —
`docs/FINGERPRINT-STORAGE-PORT.md`.

### 2026-12-06 (продолжение): tpl 1016, enroll, финальный барьер

- `make-tpl1016.py` пересобирает 980-байтный Android-`silead.tpl` в
  1016-байтный формат, который понимает загрузчик HAL. После этого HAL
  читает `f<id>.dat` и шлёт `0x1c` с полным шаблоном (dlen 94208,
  `sb[4]` = id).
- `patch-hal.sh` применяет два патча: ION-ioctl и проверка
  keymaster-challenge в enroll.
- `authcall enrollauth <secs> <path>`: enroll → (через 45 с) auth в той
  же TA-сессии.
- Итог: enroll проходит 12 шагов (`0x08` → 100), но `0x09` = `-1016`;
  `0x05 AUTH_STEP` = `-1023`. TA игнорирует AP-шаблон, пока
  `ctx[0x1b4]` (extern) и `fp_storage_normal_style` равны 0. Это
  TEE-storage, с AP не включается; подробности в
  `docs/FINGERPRINT-STORAGE-PORT.md`.

### 2026-12-06 (keymaster)

`qseecom_fp.c` получил `QSEECOM_FP_IOCTL_QUERY` (APP_LOOKUP built-in
TA).  `QSEECom_start_app` в шиме теперь умеет работать с built-in
`keymaster64` (app_id=1, `.mdt` на AP нет); HAL получает ключ `0x205`
и шлёт `0x30 SET_KEY_DATA`.  Также исправлено обнуление sb: если
`rcv_buf` внутри sb (ответ keymaster в `sb+0x40`), sb не обнуляется.
`AUTH_STEP` при этом всё равно `-1023` — TEE storage не включается.

### 2026-12-06 (загрузка TA)

Проверен вендорский `mdt_len`-путь APP_START (append-образ и плоский
образ + полный mdt): TZ отвечает `-22`. Единственный принимаемый
вариант для sileadta — плоский образ по `p_offset` с `mdt_len=0`
(status=0, TA работает). Значит storage-права не завязаны на загрузку;
это внутренняя политика TEE.

## Userspace capture + matcher (2026-12-06)

- `sileadrun.cpp` — port of the Android PoC (`/mnt/128/silead-snap.tar.gz`)
  to the mainline chroot:
  - bionic PIE, run as
    `chroot /tmp/bionicroot /system/bin/linker64 /sileadrun ...`;
  - `libQSEEComAPI.so` resolves to the shim, so `raw_modfd` uses
    `QSEECom_send_modified_cmd` instead of the vendor
    `SEND_MODFD_CMD_REQ` ioctl;
  - `alloc_dma_buf` falls back to `memfd_create` (no `/dev/ion` or
    `/dev/dma_heap` on mainline);
  - argv is shifted when bionic keeps the linker path in `argv[0]`;
  - capture waits by polling `SIFP_IOC_IRQ_STATUS` (the driver's
    `WAIT_IRQ` completion is uninterruptible; stale helpers become
    unkillable).
  Build:
  ```sh
  clang --target=aarch64-linux-android31 -O2 -fPIC -nostdinc \
    -isystem $(clang -print-resource-dir)/include \
    -I$LOS/libnativehelper/include_jni -DSL_POC_STANDALONE \
    -fno-exceptions -fno-rtti -c sileadrun.cpp -o sileadrun.o
  ld.lld -flavor gnu -pie --dynamic-linker /system/bin/linker64 -e _start \
    -o sileadrun sileadrun.o -L$R/system/lib64 -llog -ldl -lc
  ```

- `fp-match.py` — userspace NCC matcher:
  `compare a.raw b.raw`, `enroll <name>`, `verify <name>`.  It skips the
  constant row 0 and searches ±8 px.  The same-finger NCC on the current
  frames is ~0.95.

Current capture limitation: `0x02` returns `-1018`/`-1026` and the
`0x52` dump yields the **static test image** (different fingers still
correlate ~0.95, per-pixel difference ≤2).  The live-frame path still
needs the correct dump command (`0x23 CAPTURE_IMG_RAW` returns `-1001`)
or the HAL BMP dump (`silfp_bmp_get_img/save`) — the HAL auth flow
captures a frame (`0x02` rsp=0) but does not write any dump file with
`silfp_finger_set_dump_path`.

### 2026-12-07: live-frame dump attempts

- `authdump` reads the HAL's BMP globals (`base+0x64758/60/68/6c`)
  immediately from the notify callback (1028/1023/1024), before the HAL
  frees the capture.  Result: `img=0 w=0 h=0` — the auth path does not
  populate this buffer.
- `extdump` calls `silfp_ext_capture_image_test()` (and
  `silfp_ext_test_image_test_init()`): the capture returns `-1018`, the
  test init is rejected with `-1015`, buffer stays zero.
- The 0x52 dump keeps returning the static test image; 0x23 = `-1001`.
  The raw auth frame appears to exist only in TA memory (the HAL auth
  step consumes it and frees its AP buffer).

### 2026-12-09: live 64x64 frame obtained

The missing piece was the vendor's own debug dump, not a new TA command:
`silfp_impl_set_capture_dump_flag(4)` sets the internal dump flag
(`[base+0x78c]`), after which the HAL's capture/auth path fills its image
globals (`base+0x64758` = data, `+0x64760` = bits, `+0x64768/6c` = w/h).
`authcall` now reads them through `/proc/self/mem` (stripping the bionic
TBI top byte, otherwise pread returns EIO) and writes `halN.raw`.

Procedure (host):

```sh
cd tools/hal-port
LOS=/mnt/931/LIneageOS/los24 \
FOG=$LOS/out/target/product/fog \
VENDOR=$LOS/vendor/xiaomi/fog/proprietary/vendor/lib64 \
TA_DIR=/tmp/opencode/ta R=/tmp/opencode/bionicroot ./make-bionic-root.sh
sh patch-hal.sh /tmp/opencode/bionicroot/vendor/lib64/libsl_fp_impl.so
R=/tmp/opencode/bionicroot ./build-shims.sh
R=/tmp/opencode/bionicroot ./build-client.sh authcall.c /tmp/opencode/halport/authcall
cp /tmp/opencode/halport/authcall /tmp/opencode/bionicroot/
( cd /tmp/opencode && tar cf bionicroot.tar bionicroot )
adb push /tmp/opencode/bionicroot.tar /tmp/
```

TA images live in the `modem_a` partition (vfat):

```sh
adb shell 'mkdir -p /mnt/modem /lib/firmware/fp && \
  mount -t vfat -o ro /dev/disk/by-partlabel/modem_a /mnt/modem && \
  cp /mnt/modem/image/sileadta.* /lib/firmware/fp/'
```

Device side (chroot needs dev/proc/sys bind mounts):

```sh
adb shell 'cd /tmp && rm -rf bionicroot && tar xf bionicroot.tar && \
  mkdir -p bionicroot/{dev,proc,sys,tmp} && \
  for d in dev sys proc; do mount --bind /$d bionicroot/$d; done && \
  chmod 755 bionicroot/authcall && \
  chroot bionicroot /system/bin/linker64 /authcall authdump 45 /tmp/fpdata'
```

The frame is written to `/tmp/hal1.raw` inside the chroot
(`/tmp/bionicroot/tmp/hal1.raw` on the device) right after the tap.
`fp-match.py` pulls it and matches with high-pass NCC + shift/rotation
search: same finger 0.61-0.77, different fingers 0.13-0.16.
