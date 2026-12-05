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
- `initcall` вызывает `silfp_finger_init()` → **`-1009 TA_OPEN_FAILED`**.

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
