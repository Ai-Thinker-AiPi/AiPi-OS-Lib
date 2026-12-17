<p align="left">
  <a href="porting.zh.md"><img src="https://img.shields.io/badge/lang-%E4%B8%AD%E6%96%87-d73a4a?style=flat-square" alt="中文"></a>
</p>

# Porting Guide

> Target audience: engineers integrating AiPi-OS into a product repository.
> If you only need to **use** the kernel, skip to §2; if you need to **run** it on a new board, §3–§6 are mandatory.

## 1. What the artifact contains

| Path | Purpose |
|---|---|
| `lib/libaxk_core.a` | Kernel: loader, bytecode VM, capability table, ABI tag, event, mailbox, memory pool |
| `include/axk/**` | Public headers. **Never vendor a copy.** |
| `config/axk_config.h` | Frozen port configuration: OPQ slots, max tasks/queues/timers |
| `port_sample/` | Reference skeletons for both contract tables + CMake header lookup |
| `docs/` | This guide |
| `VERSION` · `MANIFEST.json` · `SYMBOLS.md` · `LICENSE` | Version line, per-file SHA256, symbol list, licence |

## 2. Integration

```bash
git submodule add https://github.com/Ai-Thinker-AiPi/AiPi-OS-Lib.git libs/axk
git -C libs/axk checkout aipi-os-beta-v0.0.4     # pin a tag, never follow main
```

```cmake
target_include_directories(your_fw PRIVATE ${CMAKE_SOURCE_DIR}/libs/axk/include)
target_link_libraries(your_fw PRIVATE ${CMAKE_SOURCE_DIR}/libs/axk/lib/libaxk_core.a)
```

The kernel is platform-neutral: it references exactly one symbol, `g_axk_osal`. Everything else is yours to provide.

## 3. The two contract tables

### 3.1 `g_axk_port` — 9 functions (`axk/platform/axk_port.h`)

| Function | Contract | BL618 hint |
|---|---|---|
| `now_us` | monotonic clock, µs | `bflb_mtimer_get_time_us()` |
| `log_printf` | printf semantics: formatting **and** output live in the port; the kernel keeps no buffer and does no formatting | `vprintf` / UART0 / ITM |
| `chan_open` | `HOST` / `PLUGIN` / `LOG` | USB CDC, UART2, UART0 |
| `chan_send` | blocking send | same |
| `chan_recv` | **non-blocking**, returns bytes read | same |
| `flash_read` / `flash_write` / `flash_erase` | must report real persistence result | `bflb_flash_*` |
| `reset` | soft reset (does not return) | `GLB_SW_System_Reset()` (SDK v2.3.40 has no `bflb_soc_reboot()`; `bflb_sys_reboot_mcs()` is behind `CONFIG_IPC`, unavailable on this board) |

### 3.2 `g_axk_osal` — 31 interfaces (`axk/kernel/axk_osal.h`)

| Group | Count | Members | FreeRTOS mapping |
|---|---|---|---|
| Task | 5 | `task_create` `task_delay` `task_delay_until` `task_prio_set` `task_delete` | `xTaskCreateStatic` etc. |
| Time | 3 | `now_ms` `now_us` `tick_hz` | `xTaskGetTickCount` |
| Mutex | 4 | `mutex_create/lock/unlock/destroy` | recursive mutex, static |
| Semaphore | 5 | `sem_create/take/give/give_isr/destroy` | counting semaphore |
| Queue | 5 | `queue_create/send/recv/send_isr/destroy` | `xQueueCreateStatic` |
| Timer | 5 | `timer_create/start/stop/change/delete` | `xTimerCreateStatic` |
| Critical / diag | 4 | `enter/exit_critical` `stack_check` `wdg_feed` | `taskENTER_CRITICAL` |

## 4. Implementation rules

1. **Static storage only.** `axk_mutex_t`, `axk_sem_t`, `axk_queue_t`, `axk_timer_t` carry an `opq` byte array; place the native object inside it. Invariant: `AXK_*_OPQ >= sizeof(native object) + 1`. Never allocate.
2. **Timeout semantics.** Return `AXK_TIMEOUT` for expiry and `AXK_ERROR` for failure; upper layers retry differently.
3. **ISR discipline.** Interrupt context may call only the `*_isr` members, must finish within 50 µs, and must not parse frames.
3.1 **The log level is a build-time external setting.** Headers read `AXK_CONFIG_LOG_LEVEL` only
   (0 = boot banner only, 1 ERR, 2 WARN, 3 INFO, 4 DBG) and never require editing AiPi-OS sources:
   kernel side `cmake -DAXK_LOG_LEVEL=n`, artifact side `AXK_LOG_LEVEL=n make -C sdk ...`,
   product side `-DAXK_CONFIG_LOG_LEVEL=n`.
4. **Critical sections** are non-blocking and short; no queue send inside.
5. **One time source.** `port.now_us` and `osal.now_us/now_ms` must derive from the same clock, otherwise trace timestamps and timeouts disagree.
6. **Handle generations.** When a slot is released and reused, bump the generation counter so stale handles fail instead of aliasing.

## 5. Header lookup

Two levels, both mandatory:

```cmake
find_path(AXK_INCLUDE_DIR NAMES axk/kernel/axk_osal.h
          HINTS ${CMAKE_CURRENT_LIST_DIR}/../include
                ${CMAKE_CURRENT_LIST_DIR}/../libs/axk/include
                ${CMAKE_SOURCE_DIR}/libs/axk/include)
if(NOT AXK_INCLUDE_DIR)
  message(FATAL_ERROR "run: git submodule update --init libs/axk")
endif()
```

Each `.c` additionally guards with `__has_include` so a missing `-I` produces one clear error instead of a wall of unknown types. `HINTS` order means the artifact wins over any same-named header a product repo happens to carry; `tools/preflight.py` (MANIFEST SHA256) catches the case where an old copy leaks in.

## 6. Acceptance checklist

| # | Check | Pass criterion |
|---|---|---|
| 1 | Submodule | `git -C libs/axk describe --tags` shows the intended tag |
| 2 | Integrity | `preflight` reports `manifest N/N` and `sdk` match |
| 3 | Link | undefined symbols limited to `g_axk_osal`, `memcpy`, `memset`, `__ashldi3`, `__lshrdi3` |
| 4 | ABI at boot | first boot step compares `axk_sys_abi_tag()` with the build-time tag |
| 5 | Runtime | one task runs, one queue round-trips, one timer fires, watchdog is fed |

## 7. Symptom → cause

| Symptom | Likely cause |
|---|---|
| `undefined reference to axk_*` | `libaxk_core.a` not linked |
| Hard fault immediately after start | ABI mismatch: `-mabi`, `-fshort-enums`, or `axk_config.h` differs |
| Tasks never switch | tick not started, or all tasks at the same priority |
| `queue_recv` always times out | `item_size` differs from the size used at creation |
| Timer callback never runs | timer service task starved or timer queue full |
| Data corruption under load | `opq` slot smaller than the native object |

## 8. Red lines

1. Do not edit headers or `config/axk_config.h` inside the artifact.
2. Do not copy the artifact into your tree — submodule only, pinned to a tag.
3. Do not bypass `*_isr` from interrupt context.
4. Do not add dynamic allocation to satisfy a missing static slot; raise `AXK_*_OPQ` in the kernel repo instead.
