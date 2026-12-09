# SYMBOLS（由 tools/make_release.py 生成）

- 制品：`aipi-os-core-beta-v0.0.5-bl618-freertos`
- VERSION：`beta-v0.0.5 088e01c 2026-12-09 gcc 14.3.0 + picolibc rv32imafdc_zicsr_zifencei ilp32d short-enums sdk=v2.3.40`
- 归档 SHA256：`2c5cef51d51ea3dd6c761ec0dc2859f9f9cfc429414ef4d6635986914f255ec9`

## 导出符号（产品可调用）

```text
axk_prog.c.obj:
00000000 T axk_prog_validate

axk_vm.c.obj:
00000000 t axk_vm_call_cap.isra.0
00000000 T axk_vm_init
00000000 T axk_vm_run
00000000 T axk_vm_step

axk_abi.c.obj:
00000000 T axk_sys_abi_tag
00000000 T axk_sys_version

axk_log.c.obj:
00000000 T axk_boot_banner
00000000 T axk_log_write

axk_event.c.obj:
00000000 T axk_event_clear
00000000 T axk_event_init
00000000 T axk_event_peek
00000000 T axk_event_set
00000000 T axk_event_wait

axk_mailbox.c.obj:
00000000 T axk_mailbox_fetch
00000000 T axk_mailbox_init
00000000 T axk_mailbox_pending
00000000 T axk_mailbox_post

axk_mempool.c.obj:
00000000 T axk_mempool_alloc
00000000 T axk_mempool_free
00000000 T axk_mempool_init
00000000 T axk_mempool_used
```

## 未定义符号（必须由产品仓解析）

允许集合：`g_axk_osal`、`g_axk_port`、`memcpy`、`memset`、`memmove`、`strlen`
以及编译器运行库（`__ashldi3`、`__lshrdi3`、`__mulsi3` 等）。

```text
axk_prog.c.obj:

axk_vm.c.obj:
         U memset

axk_abi.c.obj:

axk_log.c.obj:
         U axk_sys_abi_tag
         U axk_sys_version
         U g_axk_port
         U vsnprintf

axk_event.c.obj:
         U g_axk_osal

axk_mailbox.c.obj:
         U g_axk_osal
         U memcpy
         U memset

axk_mempool.c.obj:
         U __ashldi3
         U __lshrdi3
         U g_axk_osal
```
