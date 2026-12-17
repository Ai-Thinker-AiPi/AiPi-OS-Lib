# SYMBOLS（由 tools/make_release.py 生成）

- 制品：`aipi-os-core-beta-v0.0.35-bl618-freertos`
- VERSION：`beta-v0.0.35 0a950e7 2026-12-17 gcc 14.3.0 + picolibc rv32imafdc_zicsr_zifencei ilp32d short-enums log=0 sdk=v2.3.40 ddcp=v1.6.3`
- 归档 SHA256：`09d8c65152976eb2b0494c0b0d28ef7c4622692bc6460d45bc7e63cf06cc0fce`

## 导出符号（产品可调用）

```text
axk_prog.c.obj:
00000000 T axk_prog_load
00000000 t axk_prog_load_line
00000000 t axk_prog_load_next_token
00000000 t axk_prog_load_parse_int.part.0
00000000 t axk_prog_load_reset
00000000 t axk_prog_load_streq
00000000 T axk_prog_validate

axk_vm.c.obj:
00000000 t axk_vm_call_cap.isra.0
00000000 T axk_vm_init
00000000 T axk_vm_run
00000000 T axk_vm_step

axk_cap.c.obj:
00000000 T axk_cap_bind_local
00000000 t axk_cap_find
00000000 T axk_cap_invoke_id
00000000 T axk_cap_lookup_id
00000000 T axk_cap_reg_add
00000000 T axk_cap_reg_at
00000000 T axk_cap_reg_at_plugin
00000000 T axk_cap_reg_count
00000000 T axk_cap_set_plugin_valid
00000000 T axk_cap_set_remote
00000000 T axk_cap_set_valid
00000000 b s_axk_local
00000000 b s_axk_local_cnt
00000000 b s_axk_remote

axk_selftest.c.obj:
00000000 T axk_kernel_selftest
00000000 T axk_prog_selftest
00000000 t axk_selftest_cap
00000000 r s_axk_selftest_prog

axk_abi.c.obj:
00000000 T axk_sys_abi_tag
00000000 T axk_sys_version

axk_log.c.obj:
00000000 T axk_boot_banner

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
         U memset

axk_vm.c.obj:
         U memset

axk_cap.c.obj:
         U memcpy

axk_selftest.c.obj:
         U axk_prog_validate
         U axk_vm_init
         U axk_vm_run

axk_abi.c.obj:

axk_log.c.obj:
         U axk_sys_abi_tag
         U axk_sys_version
         U g_axk_port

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
