# 调试控制台（console）与日志转储（logdump）契约 v1.0

> 状态：**v1.0（2026-12-14）**，M6 已实现；头文件 `include/axk/packages/axk_console.h`、
> `axk_logdump.h`。二者都在内核仓、纯逻辑、无动态内存、不调用 printf / OSAL。
> 决策（关闭 dev-plan §六 待确认项）：**console 与 logdump 互不依赖**。
> 内建命令只做只读快照；`logdump` 等其它命令由消费仓用 `axk_console_register()` 追加
> （内部调 `axk_logdump_snapshot`，再用 `axk_console_write` 输出）——不把两个包耦合进内核。

---

## 一、定位与边界

| 归本仓（内核） | 归消费仓（产品仓 / 板级） |
|---|---|
| 行装配、命令分派、内建只读命令（`help/state/param/slot/diag/link`） | 决定命令从哪个通道进来（UART / `axk_link` 数据块 / USB-CDC），把收到字节 `feed` 进来 |
| 键值文本输出（自带十进制/十六进制格式化，**不用 printf**） | 提供 `write` 回调：把输出文本塞进自己的发送缓冲 / 通道（非阻塞） |
| 扩展命令注册（固定容量，静态表） | 需要写操作（改参数/切状态/重启）时自己注册扩展命令 |
| 日志环形缓冲 + 线性化快照 + 溢出/截断计数 | 何时 `append`、快照往哪送（link/UART）、是否暴露成 console 命令 |
| 全部主机单测 | 板级通道与任务节奏、busy/背压策略 |

**不做的**：console 不带行编辑/历史/自动补全，不做认证授权，不做阻塞重试；logdump 不写文件、不格式化日志（`AXK_LOG*` 宏与 `log_printf` 仍是日志的产出路径，logdump 只是缓存行）。

---

## 二、logdump 契约（`axk_logdump_*`）

实例 `axk_logdump_t` ≈ **1.1 KB**（1024 字节环形区 + 统计），**必须静态分配**。单生产者、任务上下文调用、不加锁。

| 常量 | 值 | 说明 |
|---|---|---|
| `AXK_LOGDUMP_BUF_BYTES` | 1024 | 环形缓冲字节数（含每行 2 字节记录头） |
| `AXK_LOGDUMP_LINE_MAX` | 128 | 单行文本最大字节数（不含换行、不含 2 字节头） |

**记录格式**：`[len u16 小端][文本 len 字节]`，文本**不含换行**；行文本超长时截断到 128 并
`truncated_lines++`；插入前空间不足则**逐行挤掉最旧的行**并 `dropped_lines++`。空行（len=0）允许。

**API**：
```c
int32_t axk_logdump_init(axk_logdump_t *ld);
int32_t axk_logdump_append(axk_logdump_t *ld, const char *line, uint32_t len);
int32_t axk_logdump_status(const axk_logdump_t *ld, axk_logdump_stats_t *out);
int32_t axk_logdump_snapshot(const axk_logdump_t *ld, char *out, uint32_t cap,
                             uint32_t *out_len, uint8_t *truncated);
int32_t axk_logdump_clear(axk_logdump_t *ld);
```

- **快照**：把当前缓存按"最旧→最新"线性化为文本，**每行以 `\n` 结尾**；只拷贝**完整行**，
  放不下的行不拆半（`truncated=1`）；`cap=0` 且 `out=NULL` 时只探测（`out_len=0`、`truncated` 指示是否有内容）；
  快照**不修改**环形缓冲；有界工作量（最多 1024 字节 + 记录数），不回调、不等待 → **不阻塞业务任务**。
- **统计** `axk_logdump_stats_t`：`records`、`bytes`（当前占用）、`lines_total`、`text_bytes_total`、
  `dropped_lines`（溢出挤掉的最旧行数）、`truncated_lines`（单行超长截断次数）。
- **清空**：清缓冲并把全部计数归零。

**接线示例（消费仓）**——把快照送出去：
```c
static char snap[AXK_LOGDUMP_BUF_BYTES + 64];
uint32_t n = 0; uint8_t tr = 0;
if (axk_logdump_snapshot(&g_log, snap, sizeof(snap), &n, &tr) == AXK_OK) {
    (void)axk_link_begin(&g_link, id, n);   /* 或自己通道发送 */
    (void)axk_link_send(&g_link, (const uint8_t *)snap, n);
    (void)axk_link_end(&g_link);
}
```

---

## 三、console 契约（`axk_console_*`）

实例 `axk_console_t` ≈ **0.4 KB**（输入行 129 字节 + 扩展命令表 + 统计），**必须静态分配**；单生产者、任务上下文。

| 常量 | 值 | 说明 |
|---|---|---|
| `AXK_CONSOLE_LINE_MAX` | 128 | 输入单行最大字节（不含换行；超长整行丢弃并计数） |
| `AXK_CONSOLE_NAME_MAX` | 12 | 命令名最大字节（含结尾零） |
| `AXK_CONSOLE_CUSTOM_MAX` | 4 | 可在内建 6 个之外追加的扩展命令数 |

**API**：
```c
int32_t axk_console_init(axk_console_t *c, axk_console_write_fn write, void *write_ctx,
                         const axk_console_backend_t *be);
int32_t axk_console_register(axk_console_t *c, const char *name, axk_console_cmd_fn fn, void *ctx);
int32_t axk_console_feed(axk_console_t *c, const uint8_t *data, uint32_t len);
int32_t axk_console_write(axk_console_t *c, const char *text, uint32_t len);
int32_t axk_console_status(const axk_console_t *c, axk_console_status_t *out);
```

- `write` 回调（非阻塞）：把文本追加到通道/缓冲；返回非 OK 计入 `write_errors`（不阻塞、不重试）。
- `be`（`axk_console_backend_t`）对象指针：`state/param/slot/diag/link` 可为空（对应命令报 `not attached`）；
  `now_ms` 可选（仅 `diag` 算 uptime，缺省按 0）。
- **输入解析**：`feed` 可任意分片；遇 `\n` 执行一行，`\r` 忽略，**行内 NUL 忽略**，`\r\n` 与 `\n` 均可；
  只有换行才执行（末尾无换行的输入留在实例里等下一次）；空行（仅空格）忽略；前导空格与命令/参数间多空格被吸收；
  一行超过 `AXK_CONSOLE_LINE_MAX` → 整行丢弃并输出 `error: line too long\n`（`truncated_lines++`、`errors++`）。
  没有行编辑/历史/补全。
- **输出是文本 key=value，全部用内置十进制/大写十六进制格式化（零 printf/snprintf）**。
- `axk_console_write` 供命令处理函数输出；命令返回 `AXK_ERROR` 时 `errors++`。
- 统计 `axk_console_status_t`：`lines`（执行过的非空命令）、`errors`、`write_errors`、`truncated_lines`。

### 内建命令表（冻结，只读）

| 命令 | 后端 | 输出（精确文本，行尾 `\n`） |
|---|---|---|
| `help` | — | `built-in: help state param slot diag link`；再一行 `custom: (none)` 或 `custom: <n1> <n2>...` |
| `state` | `be.state` | `state phase=<idle\|run\|fault> last_diag=<u32> boot_ok=<u32> source=<0\|1\|2> seq=<u32> degraded=<0\|1>` |
| `param` | `be.param` | 首行 `param source=<n> seq=<n> degraded=<n>`；随后每键一行 `key=<id> len=<n> value=<大写HEX>` |
| `slot` | `be.slot` | `slot active=<idx>` 或 `slot active=none`；随后 `slot idx=<0\|1> state=<0..3> seq=<n> tries=<n>` 两行（state 数值：0=EMPTY 1=PENDING 2=VALID 3=BAD） |
| `diag` | `be.diag` (+`now_ms`) | `diag uptime_ms=<n> heartbeats=<n> misses=<n> check_runs=<n> check_fails=<n> faults=<n> last_fault=<n> healthy=<0\|1>` |
| `link` | `be.link` | 两行：`link rx_bytes=.. rx_blocks=.. rx_eot=.. rx_crc_err=.. rx_blk_err=.. rx_desync_bytes=.. rx_short_events=..`；`link tx_blocks=.. tx_bytes=.. tx_partial=.. tx_err=.. tx_xfers=.. rx_xfers_ok=.. rx_xfers_bad=.. rx_xfer_gaps=..` |

- 所有内建命令**不接受参数**：带了参数输出 `error: unexpected argument\n`（`errors++`）；
  后端未接线输出 `error: <name> not attached\n`（`errors++`）；后端读取失败输出 `error: <name> read failed\n`。
- 未知命令：`error: unknown command: <name>\n`；错误文本固定，便于上位机断言。

### 扩展命令

```c
int32_t axk_console_register(axk_console_t *c, const char *name, axk_console_cmd_fn fn, void *ctx);
/* 名字 1..11 字节，不得与内建或已注册重名；容量 4；fn 非空 */
```
**console 与 logdump 无互相依赖**：需要 `logdump` 命令时，消费仓/测试注册一个自定义命令即可：
```c
static int32_t cmd_logdump(axk_console_t *c, const char *args, void *ctx) {
    static char snap[AXK_LOGDUMP_BUF_BYTES + 64];
    uint32_t n = 0; uint8_t tr = 0;
    if (axk_logdump_snapshot((const axk_logdump_t *)ctx, snap, sizeof(snap), &n, &tr) != AXK_OK) return AXK_ERROR;
    return axk_console_write(c, snap, n);
}
axk_console_register(&g_console, "logdump", cmd_logdump, &g_log);
```

---

## 四、与 `axk_link` 对接（W21 回环，已在 `tests/test_console.c` 落地）

```
上位机 → axk_link（begin/send/end，命令文本作为一次传输的载荷）
        → 设备侧 on_block 收齐 → axk_console_feed(字节)
        → 内建/扩展命令执行 → write 回调攒到输出缓冲
        → 设备侧 axk_link（begin/send/end）把输出作为响应传回
        → 上位机收齐、结算 OK → 校验响应文本
```

测试里用两对 link 实例与内存线路做了 **state 命令**与 **扩展 `logdump` 命令**两条回环：
- `state\n` → 响应 `state phase=run last_diag=0 boot_ok=0 source=1 seq=1 degraded=0\n`，结算 `AXK_LINK_XFER_OK`、长度一致；
- `logdump\n` → 响应就是快照文本 `log line one\nlog line two\n`。
说明：链路收/发都在任务上下文，`on_block` 只做拷贝；`feed` 在 link 回调之外调用（不要在 link 回调里调 console 再写 link）。

---

## 五、测试与判据（M6 退出条件）

- `test_logdump.c`：参数校验；追加/顺序/空行；超长行截断（`truncated_lines`）；**恰好填满 1024 不丢**、
  第 9 行挤出最旧行（`dropped_lines=1`，回绕后最旧→最新顺序正确、每行 `\n` 结尾）；快照截断保护
  （容量 9/8/7/2 的完整行边界、`cap=0` 探测、`truncated` 标志、快照无副作用）；`clear` 归零。
- `test_console.c`：参数/未初始化防御；分片 feed、半行不执行、`\r\n`、空行、前导/多空格、NUL 忽略、
  未知命令、多余参数、超长行丢弃后可恢复、写失败计数；扩展命令（空名/超长/重名/覆盖内建/表满、help 列出、
  参数透传、失败计数）；未接线 5 条命令；`state/param/slot/diag/link` 真实实例输出逐字节断言；
  真实/伪造/未初始化后端的各错误分支；**link ↔ console ↔ logdump 两条回环**（响应文本 + 结算 OK + 长度）。
- 不允许动态分配：两个模块只用调用方提供的静态实例，无 malloc；无 printf/snprintf（只用内置格式化）。
- 本地结果（2026-12-14）：ctest linux 40 / sim 31 / E1 36 / TSan 40（0 race）/ Windows 33 全绿；
  覆盖率 `axk_console.c` **100%**、`axk_logdump.c` **100%**（行），全仓 97.1%（门槛 95%）。

---

## 六、不做 / 后续

- console 没有写命令（改参数/切状态/重启）——需要时由消费仓注册扩展命令，或后续单独立项；
- 不提供命令行认证/权限控制（调试口由产品决定是否开放）；
- logdump 不持久化、不做多级日志过滤、不格式化日志（`AXK_LOG*` 的落地仍走平台 `log_printf`）；
- 两者都是单生产者：若要在中断/多任务里同时 append/feed，需要消费仓自己串行化（队列/锁）。
