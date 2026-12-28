# SYMBOLS（由 tools/make_release.py 生成）

- 制品：`aipi-os-core-beta-v0.0.44-bl618-freertos`
- VERSION：`beta-v0.0.44 69effcf 2026-12-28 gcc 14.3.0 + picolibc rv32imafdc_zicsr_zifencei ilp32d short-enums log=0 sdk=v2.3.41 ddcp=v1.0.0`
- 归档 SHA256：`54021c7164b9f2a97c4a3e4f86454520b23d63f6451c718f20c66fce0c4fcc6d`

## 导出符号（产品可调用）

```text
axk_crc.c.obj:
00000000 T axk_crc16_xmodem
00000000 T axk_crc32

axk_prog.c.obj:
00000000 T axk_prog_load
00000000 t axk_prog_load_line
00000000 t axk_prog_load_next_token
00000000 t axk_prog_load_parse_int.part.0
00000000 t axk_prog_load_reset
00000000 t axk_prog_load_streq
00000000 T axk_prog_validate

axk_runfile.c.obj:
00000000 t axk_rf_key_is
00000000 t axk_rf_read_array_head.constprop.0
00000000 t axk_rf_read_head.constprop.0
00000000 t axk_rf_read_text
00000000 t axk_rf_read_uint.constprop.0
00000000 T axk_runfile_decode
00000000 T axk_runfile_decode_ex
00000000 T axk_runfile_set_verifier
00000000 b s_axk_rf_verifier

axk_vm.c.obj:
00000000 t axk_vm_call_cap
00000000 T axk_vm_init
00000000 t axk_vm_push
00000000 T axk_vm_rewind
00000000 T axk_vm_run
00000000 T axk_vm_run_ex
00000000 t axk_vm_run_impl
00000000 T axk_vm_step
00000000 T axk_vm_step_ex
00000000 t axk_vm_step_impl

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

axk_ddcp.c.obj:
00000000 r CSWTCH.220
00000000 t axk_ddcp_bounded_len
00000000 T axk_ddcp_build_call
00000000 T axk_ddcp_build_error
00000000 T axk_ddcp_build_event
00000000 T axk_ddcp_build_initialize
00000000 T axk_ddcp_build_initialize_result
00000000 T axk_ddcp_build_manifest_fields
00000000 T axk_ddcp_build_manifest_header
00000000 T axk_ddcp_build_manifest_request
00000000 T axk_ddcp_build_notification
00000000 T axk_ddcp_build_pong
00000000 T axk_ddcp_build_request
00000000 T axk_ddcp_build_result_value
00000000 T axk_ddcp_build_tools
00000000 T axk_ddcp_build_tools_list_request
00000000 T axk_ddcp_build_tools_page
00000000 t axk_ddcp_cursor_ok
00000000 T axk_ddcp_error_is_app
00000000 T axk_ddcp_framer_feed
00000000 T axk_ddcp_framer_idle
00000000 T axk_ddcp_framer_reset
00000000 t axk_ddcp_iter_next
00000000 t axk_ddcp_json_bool
00000000 t axk_ddcp_json_int
00000000 t axk_ddcp_json_number_skip
00000000 t axk_ddcp_json_skip
00000000 t axk_ddcp_json_string
00000000 T axk_ddcp_manifest_field_valid
00000000 T axk_ddcp_manifest_header_valid
00000000 t axk_ddcp_manifest_ident_ok
00000000 T axk_ddcp_manifest_iter_advance
00000000 T axk_ddcp_manifest_iter_cursor
00000000 T axk_ddcp_manifest_iter_init
00000000 t axk_ddcp_manifest_read_text
00000000 T axk_ddcp_manifest_state_class_name
00000000 t axk_ddcp_meta_text_ok
00000000 T axk_ddcp_parse
00000000 T axk_ddcp_parse_diag
00000000 t axk_ddcp_parse_impl.constprop.0
00000000 T axk_ddcp_parse_manifest_page
00000000 t axk_ddcp_parse_object
00000000 T axk_ddcp_parse_tools
00000000 t axk_ddcp_parse_tools_common
00000000 T axk_ddcp_parse_tools_ex
00000000 T axk_ddcp_parse_tools_page
00000000 t axk_ddcp_put
00000000 t axk_ddcp_put_head.constprop.0
00000000 t axk_ddcp_put_int
00000000 t axk_ddcp_put_lit
00000000 t axk_ddcp_put_str
00000000 t axk_ddcp_read_value
00000000 t axk_ddcp_skip_ws
00000000 T axk_ddcp_tool_id
00000000 T axk_ddcp_tool_kind_name
00000000 r axk_ddcp_tool_kind_names
00000000 T axk_ddcp_tool_parse
00000000 T axk_ddcp_tools_iter_advance
00000000 T axk_ddcp_tools_iter_cursor
00000000 T axk_ddcp_tools_iter_init
00000000 T axk_ddcp_utf8_clip
00000000 r hex.0

axk_link.c.obj:
00000000 T axk_link_begin
00000000 T axk_link_close
00000000 T axk_link_count_blocks
00000000 t axk_link_discard
00000000 t axk_link_drop
00000000 T axk_link_end
00000000 t axk_link_expire_front
00000000 T axk_link_feed
00000000 t axk_link_finish_pending
00000000 T axk_link_init
00000000 T axk_link_open
00000000 t axk_link_parse
00000000 T axk_link_poll
00000000 T axk_link_reset
00000000 T axk_link_send
00000000 T axk_link_send_eot
00000000 t axk_link_send_header
00000000 T axk_link_set_sink
00000000 T axk_link_set_xfer_sink
00000000 T axk_link_stats_get
00000000 T axk_link_tick
00000000 t axk_link_tx_commit
00000000 t axk_link_tx_flush
00000000 t axk_link_tx_frame

axk_ddcp_transport.c.obj:
00000000 t axk_ddcp_cancel
00000000 t axk_ddcp_handshake_impl
00000000 t axk_ddcp_lock
00000000 t axk_ddcp_run
00000000 t axk_ddcp_start
00000000 T axk_ddcp_transport_call
00000000 T axk_ddcp_transport_error_code
00000000 T axk_ddcp_transport_feed
00000000 T axk_ddcp_transport_handshake
00000000 T axk_ddcp_transport_handshake_plugin
00000000 T axk_ddcp_transport_init
00000000 T axk_ddcp_transport_last_reason
00000000 T axk_ddcp_transport_manifest_get
00000000 T axk_ddcp_transport_reset
00000000 T axk_ddcp_transport_server_info
00000000 T axk_ddcp_transport_tool_meta_bad
00000000 t axk_ddcp_tx_all
00000000 r nl.0

axk_ddcp_cap_bridge.c.obj:
00000000 t axk_ddcp_cap_sink
00000000 T axk_ddcp_transport_attach_cap
00000000 b s_axk_cap_tp

axk_ddcp_event.c.obj:
00000000 T axk_ddcp_event_ring_clear
00000000 T axk_ddcp_event_ring_drain
00000000 T axk_ddcp_event_ring_init
00000000 T axk_ddcp_event_ring_on_event
00000000 T axk_ddcp_event_ring_pop
00000000 T axk_ddcp_event_ring_push
00000000 T axk_ddcp_event_ring_status

axk_cap_report.c.obj:
00000000 T axk_ddcp_cap_report_json
00000000 T axk_ddcp_cap_report_json_with_display
00000000 T axk_ddcp_display_json
00000000 t axk_rep_ch
00000000 t axk_rep_i32
00000000 t axk_rep_raw
00000000 t axk_rep_str
00000000 t axk_rep_u32
00000000 r hex.1
00000000 r prefix.0

axk_host_ctrl.c.obj:
00000000 r CSWTCH.92
00000000 r CSWTCH.94
00000000 t axk_hc_append
00000000 t axk_hc_dispatch
00000000 t axk_hc_event_result_error
00000000 t axk_hc_get_uint.constprop.0
00000000 t axk_hc_next_report
00000000 t axk_hc_put_i64
00000000 t axk_hc_put_u64
00000000 t axk_hc_reply_error
00000000 t axk_hc_reply_ok
00000000 t axk_hc_scan_string
00000000 t axk_hc_scan_u64
00000000 t axk_hc_skip_value
00000000 t axk_hc_skip_ws
00000000 T axk_host_ctrl_clear_reboot_requested
00000000 T axk_host_ctrl_handle_json
00000000 T axk_host_ctrl_handle_run
00000000 T axk_host_ctrl_init
00000000 T axk_host_ctrl_next_capability_report
00000000 T axk_host_ctrl_next_state_report
00000000 T axk_host_ctrl_period_ms
00000000 T axk_host_ctrl_reboot_requested
00000000 T axk_host_ctrl_set_cap_invoke
00000000 T axk_host_ctrl_set_cap_report
00000000 T axk_host_ctrl_set_report_buffer
00000000 T axk_host_ctrl_set_runtime
00000000 T axk_host_ctrl_set_state_report
00000000 T axk_host_ctrl_start_capability_report
00000000 T axk_host_ctrl_start_state_report
00000000 r tbl.0

axk_sched.c.obj:
00000000 T axk_sched_add
00000000 t axk_sched_dispatch
00000000 T axk_sched_init
00000000 T axk_sched_next_deadline
00000000 t axk_sched_realign
00000000 T axk_sched_remove
00000000 T axk_sched_tick
00000000 T axk_sched_tick_ex
00000000 t axk_sched_tick_impl.part.0
00000000 T axk_sched_trigger

axk_diag.c.obj:
00000000 T axk_diag_beat
00000000 T axk_diag_check_add
00000000 T axk_diag_init
00000000 T axk_diag_note_fault
00000000 T axk_diag_status
00000000 T axk_diag_tick

axk_slot.c.obj:
00000000 T axk_slot_active
00000000 T axk_slot_boot
00000000 T axk_slot_crc32
00000000 T axk_slot_info
00000000 T axk_slot_init
00000000 T axk_slot_load
00000000 T axk_slot_mark_good
00000000 T axk_slot_write_abort
00000000 T axk_slot_write_begin
00000000 T axk_slot_write_commit
00000000 T axk_slot_write_data
00000000 t axk_slot_write_hdr

axk_persist.c.obj:
00000000 T axk_persist_commit
00000000 t axk_persist_get_u32
00000000 T axk_persist_hdr_get
00000000 T axk_persist_hdr_put
00000000 t axk_persist_hdr_put.part.0
00000000 T axk_persist_probe
00000000 T axk_persist_seq_newer

axk_param.c.obj:
00000000 t axk_param_build_defaults
00000000 T axk_param_commit
00000000 t axk_param_entries_valid
00000000 T axk_param_factory_reset
00000000 T axk_param_get
00000000 T axk_param_init
00000000 T axk_param_reset_defaults
00000000 T axk_param_set
00000000 T axk_param_status

axk_state.c.obj:
00000000 T axk_state_commit
00000000 T axk_state_get
00000000 T axk_state_init
00000000 T axk_state_set_boot_ok
00000000 T axk_state_status
00000000 T axk_state_transition

axk_console.c.obj:
00000000 t axk_console_cmd_diag
00000000 t axk_console_cmd_help
00000000 t axk_console_cmd_link
00000000 t axk_console_cmd_param
00000000 t axk_console_cmd_slot
00000000 t axk_console_cmd_state
00000000 T axk_console_feed
00000000 T axk_console_init
00000000 t axk_console_no_args.isra.0
00000000 t axk_console_not_attached.isra.0
00000000 t axk_console_put_u32
00000000 t axk_console_puts
00000000 T axk_console_register
00000000 T axk_console_status
00000000 T axk_console_write
00000000 r s_axk_builtins
00000000 r s_axk_hex.0

axk_logdump.c.obj:
00000000 T axk_logdump_append
00000000 T axk_logdump_clear
00000000 T axk_logdump_init
00000000 T axk_logdump_snapshot
00000000 T axk_logdump_status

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
axk_crc.c.obj:

axk_prog.c.obj:
         U memset

axk_runfile.c.obj:
         U axk_crc32
         U axk_prog_validate
         U memset

axk_vm.c.obj:
         U memset

axk_cap.c.obj:
         U memcpy

axk_selftest.c.obj:
         U axk_prog_validate
         U axk_vm_init
         U axk_vm_run

axk_ddcp.c.obj:
         U memcmp
         U memcpy
         U memset
         U strcmp
         U strlen

axk_link.c.obj:
         U axk_crc16_xmodem
         U memcpy
         U memmove
         U memset

axk_ddcp_transport.c.obj:
         U axk_cap_reg_add
         U axk_ddcp_build_call
         U axk_ddcp_build_initialize
         U axk_ddcp_build_manifest_request
         U axk_ddcp_build_notification
         U axk_ddcp_build_tools_list_request
         U axk_ddcp_framer_feed
         U axk_ddcp_framer_reset
         U axk_ddcp_manifest_iter_advance
         U axk_ddcp_manifest_iter_cursor
         U axk_ddcp_manifest_iter_init
         U axk_ddcp_parse
         U axk_ddcp_parse_manifest_page
         U axk_ddcp_parse_tools_page
         U axk_ddcp_tools_iter_advance
         U axk_ddcp_tools_iter_cursor
         U axk_ddcp_tools_iter_init
         U g_axk_osal
         U memcpy
         U memset
         U strcmp

axk_ddcp_cap_bridge.c.obj:
         U axk_cap_set_remote
         U axk_ddcp_transport_call

axk_ddcp_event.c.obj:
         U memset

axk_cap_report.c.obj:
         U axk_cap_reg_at
         U axk_cap_reg_count
         U axk_ddcp_tool_kind_name

axk_host_ctrl.c.obj:
         U __udivdi3
         U __umoddi3
         U axk_runfile_decode_ex
         U axk_slot_crc32
         U axk_slot_info
         U axk_slot_write_abort
         U axk_slot_write_begin
         U axk_slot_write_commit
         U axk_slot_write_data
         U memcmp
         U memcpy
         U memset
         U strcmp
         U strlen

axk_sched.c.obj:
         U axk_vm_init
         U axk_vm_rewind
         U axk_vm_run
         U axk_vm_run_ex
         U memset

axk_diag.c.obj:
         U memset

axk_slot.c.obj:
         U axk_crc32
         U memcpy
         U memset

axk_persist.c.obj:
         U axk_crc32
         U memcpy
         U memset

axk_param.c.obj:
         U axk_crc32
         U axk_persist_commit
         U axk_persist_probe
         U axk_persist_seq_newer
         U memcmp
         U memcpy
         U memset

axk_state.c.obj:
         U axk_crc32
         U axk_persist_commit
         U axk_persist_probe
         U axk_persist_seq_newer
         U memcpy
         U memset

axk_console.c.obj:
         U axk_diag_status
         U axk_link_stats_get
         U axk_param_get
         U axk_param_status
         U axk_slot_active
         U axk_slot_info
         U axk_state_get
         U axk_state_status
         U memcpy
         U memset
         U strcmp
         U strlen

axk_logdump.c.obj:
         U memset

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
