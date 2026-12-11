<p align="left">
  <a href="porting.md"><img src="https://img.shields.io/badge/lang-English-2f6f9f?style=flat-square" alt="English"></a>
</p>

# 适配说明

> 读者：把 AiPi-OS 接进产品仓的工程师。
> 只用内核 → 看 §2；要在新板子上跑起来 → §3–§6 全部必读。

## 一、制品里有什么

| 路径 | 用途 |
|---|---|
| `lib/libaxk_core.a` | 内核：装载器、字节码 VM、能力表、ABI 标记、事件、邮箱、内存池 |
| `include/axk/**` | 公共头文件，**不要自己抄一份** |
| `config/axk_config.h` | 冻结的端口配置：OPQ 槽尺寸、任务/队列/定时器上限 |
| `port_sample/` | 两张契约表的参考骨架 + CMake 头文件查找 |
| `docs/` | 本说明 |
| `VERSION` · `MANIFEST.json` · `SYMBOLS.md` · `LICENSE` | 版本行、逐文件 SHA256、符号清单、许可 |

## 二、接入

```bash
git submodule add https://github.com/Ai-Thinker-AiPi/AiPi-OS-Lib.git libs/axk
git -C libs/axk checkout aipi-os-beta-v0.0.4     # 钉 tag，不要跟 main
```

```cmake
target_include_directories(your_fw PRIVATE ${CMAKE_SOURCE_DIR}/libs/axk/include)
target_link_libraries(your_fw PRIVATE ${CMAKE_SOURCE_DIR}/libs/axk/lib/libaxk_core.a)
```

内核是平台无关的：它只引用一个外部符号 `g_axk_osal`，其余全部由产品仓提供。

## 三、两张契约表

### 3.1 `g_axk_port` —— 9 个函数（`axk/platform/axk_port.h`）

| 函数 | 契约 | BL618 上怎么落 |
|---|---|---|
| `now_us` | 单调时钟，微秒 | `bflb_mtimer_get_time_us()` |
| `log_printf` | 日志输出（**printf 语义**）：格式化与落地都在端口，内核不内置打印、不留缓冲 | `vprintf` / UART0 / ITM |
| `chan_open` | `HOST` / `PLUGIN` / `LOG` | USB CDC、UART2、UART0 |
| `chan_send` | 阻塞发送 | 同上 |
| `chan_recv` | **非阻塞**，返回实收字节数 | 同上 |
| `flash_read` / `flash_write` / `flash_erase` | 必须反映真实落盘结果 | `bflb_flash_*` |
| `reset` | 软复位（不返回） | `GLB_SW_System_Reset()`（SDK v2.3.40 无 `bflb_soc_reboot()`；`bflb_sys_reboot_mcs()` 被 `CONFIG_IPC` 包住，本板取不到） |

### 3.2 `g_axk_osal` —— 31 个接口（`axk/kernel/axk_osal.h`）

| 组 | 数量 | 成员 | FreeRTOS 对应 |
|---|---|---|---|
| 任务 | 5 | `task_create` `task_delay` `task_delay_until` `task_prio_set` `task_delete` | `xTaskCreateStatic` 等 |
| 时间 | 3 | `now_ms` `now_us` `tick_hz` | `xTaskGetTickCount` |
| 互斥 | 4 | `mutex_create/lock/unlock/destroy` | 递归互斥，静态创建 |
| 信号量 | 5 | `sem_create/take/give/give_isr/destroy` | 计数信号量 |
| 队列 | 5 | `queue_create/send/recv/send_isr/destroy` | `xQueueCreateStatic` |
| 定时器 | 5 | `timer_create/start/stop/change/delete` | `xTimerCreateStatic` |
| 临界与诊断 | 4 | `enter/exit_critical` `stack_check` `wdg_feed` | `taskENTER_CRITICAL` |

### 3.3 FreeRTOS 端口的三个行为约定（接真机前必读）

1. **定时器操作有 1 个 tick 的同步代价**：`timer_start/stop/change/delete` 会发一条命令给定时器守护任务，并用一次性栅栏探针等它落地，保证"stop 之后不会再有回调""delete 真正释放"。1 kHz 下约 **1 ms/次**，且命令队列拥塞超过 1 s 时该次操作返回 `AXK_ERROR`。别在硬实时路径上频繁起停定时器。
2. **`configTIMER_TASK_STACK_DEPTH` 必须 ≥ 512 字**：定时器回调跑在守护任务里，bouffalo 默认只有 128 字（512 B），重回调会溢出。要么调大，要么约定"回调只做投递/释放"。
3. **任务物理池 = `AXK_MAX_TASKS + 2`**：`task_delete()` 只释放逻辑槽（线程体继续跑到 return），物理 TCB/栈在 return 后回收；调用后**永不 return** 的任务会占住一个物理位（含 4 KB 栈），只有 2 个余量。

## 四、实现要点

1. **只做静态存储。** `axk_mutex_t`、`axk_sem_t`、`axk_queue_t`、`axk_timer_t` 里的 `opq` 字节数组就是放原生对象的地方；不变式 `AXK_*_OPQ >= sizeof(原生对象) + 1`。禁止动态分配。
2. **超时语义。** 超时返回 `AXK_TIMEOUT`，失败返回 `AXK_ERROR`；上层对两者的重试策略不同，不要混用。
3. **中断纪律。** 中断里只调 `*_isr` 成员，单次 ≤ 50 µs，不解析协议帧。
3.1 **日志级别是外部配置。** 头文件只读 `AXK_CONFIG_LOG_LEVEL`（0 只打启动横幅 / 1 ERR / 2 WARN / 3 INFO / 4 DBG），
   由你的构建系统定义，**不需要改 AiPi-OS 源码**：内核侧 `cmake -DAXK_LOG_LEVEL=n`，
   制品侧 `AXK_LOG_LEVEL=n make -C sdk ...`，产品侧 `-DAXK_CONFIG_LOG_LEVEL=n`。
4. **临界区**短、不阻塞、不在里面发队列。
5. **统一时间源。** `port.now_us` 与 `osal.now_us/now_ms` 必须同源，否则轨迹时间戳与超时判断会互相打架。
6. **句柄代际。** 槽位回收再分配时递增代际号，让过期句柄报错而不是指向新对象。

## 五、头文件查找

两级，都必需：

```cmake
find_path(AXK_INCLUDE_DIR NAMES axk/kernel/axk_osal.h
          HINTS ${CMAKE_CURRENT_LIST_DIR}/../include
                ${CMAKE_CURRENT_LIST_DIR}/../libs/axk/include
                ${CMAKE_SOURCE_DIR}/libs/axk/include)
if(NOT AXK_INCLUDE_DIR)
  message(FATAL_ERROR "先执行：git submodule update --init libs/axk")
endif()
```

每个 `.c` 再用 `__has_include` 兜一层：少了 `-I` 只报一条明确错误，而不是一屏未知类型。
`HINTS` 的顺序保证**制品优先**，产品仓里偶然存在的同名头文件顶不掉它；真的被旧副本顶掉时，由产品仓 `tools/preflight.py`（MANIFEST 逐文件 SHA256）抓出来。

## 六、验收清单

| # | 检查 | 通过判据 |
|---|---|---|
| 1 | 子模块 | `git -C libs/axk describe --tags` 是预期 tag |
| 2 | 完整性 | `preflight` 输出 `manifest N/N` 且 `sdk` 一致 |
| 3 | 链接 | 未定义符号只剩 `g_axk_osal`、`memcpy`、`memset`、`__ashldi3`、`__lshrdi3` |
| 4 | 启动 ABI | 启动首项比对 `axk_sys_abi_tag()` 与编译期 tag |
| 5 | 运行 | 一个任务在跑、一个队列收发通、一个定时器回调、看门狗被喂 |

## 七、症状 → 原因

| 症状 | 大概率原因 |
|---|---|
| `undefined reference to axk_*` | 没链接 `libaxk_core.a` |
| 启动即硬故障 | ABI 不一致：`-mabi`、`-fshort-enums` 或 `axk_config.h` 不同 |
| 任务永不切换 | tick 没启动，或任务全在同优先级 |
| `queue_recv` 总是超时 | `item_size` 与创建时不一致 |
| 定时器不回调 | 定时器服务任务被饿死，或定时器队列满 |
| 负载升高后数据错乱 | `opq` 槽比原生对象小 |

## 八、红线

1. 不改制品里的头文件与 `config/axk_config.h`；
2. 不把制品拷进自己仓，只用 submodule 且钉 tag；
3. 中断上下文不得绕过 `*_isr`；
4. 静态槽不够用时，回内核仓调 `AXK_*_OPQ`，不要在产品仓补动态分配。
