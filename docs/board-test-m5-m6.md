# M5/M6 上板测试说明：掉电保存（param/state）+ 调试控制台 / 日志转储

> 适用制品：**`aipi-os-beta-v0.0.27` 起**（内核 `616c973`，DDCP `v1.5.2`，SDK `v2.3.40`；
> `v0.0.28` 的库与 `v0.0.27` 字节一致、只多文档）
> 上板回执：**2026-12-15 产品仓按本说明在 AiPi-MagicV1 上跑完 A1–F2 共 23 条全部 PASS**
> （产品仓 `d0a0bee`/`b480d77`；报告归档于制品库 `docs/board-test-m5-m6-report.md`）
> 执行方：**产品仓**（烧录、串口、上板都归产品仓）｜判据来源：本仓主机用例与契约
> 契约：[state-param-contract.md](state-param-contract.md) v1.0、[console-logdump-contract.md](console-logdump-contract.md) v1.0
> 目的：在真实板子上确认 M5（掉电保存）与 M6（console + logdump）行为与主机判据一致。

---

## 一、上板前检查

1. `libs/aipi-os` 已固定到 `aipi-os-beta-v0.0.27`（或更新），头文件可见：
   `include/axk/service/axk_param.h`、`axk_state.h`、`axk_persist.h`；
   `include/axk/packages/axk_console.h`、`axk_logdump.h`。
2. 产品仓已实现 **`axk_slot_io_t` 的 read/write/erase**（映射到自己的 Flash 驱动/分区），
   并给 state、param 各一份 `axk_slot_io_t`（`ctx` 里放各自分区基址）；分区表按 §二 留空间。
3. 实例全部**静态/全局**：`axk_param_t` ≈1.2 KB、`axk_logdump_t` ≈1.1 KB、`axk_console_t` ≈0.4 KB、`axk_state_t` 很小。
4. 单生产者：`axk_console_feed`、`axk_logdump_append`、`axk_param_*`、`axk_state_*` 只在**任务上下文**调用
   （不要在 ISR 或 link 的 block 回调里调）；`write` 回调非阻塞。
5. 测试命令（改参数/切状态/commit）用产品仓注册的**扩展命令**或调试代码触发（内核内建命令只读）。

---

## 二、空间与分区（产品分区表自行评估）

内核只访问每个区域的 `[0, 2 × sector_bytes)`，A/B 各一个擦除扇区；要求
`sector_bytes ≥ 24 + 载荷`、为擦除粒度整数倍，并在 `cfg.sector_bytes` 传入。

| 镜像 | 载荷 | 每份最小 | 扇区数 |
|---|---|---|---|
| state | 8 B（`phase/last_diag/boot_ok`） | **32 B** | 2（A/B） |
| param | `nkeys × 36`：16 键 ×32 B 值 = 576 B | **600 B**（16 键时） | 2（A/B） |

按擦除粒度折算两区合计：256 B→**2 KB**；1 KB→**4 KB**；2 KB→**8 KB**；4 KB→**16 KB**（建议两区各 ≥4 KB）。

---

## 三、接线（最小）

```c
/* 1) Flash 后端：读/写/擦（与 axk_slot_io_t 同形，直接复用；两个区域各一个 ctx） */
static int32_t board_store_read(void *ctx, uint32_t off, void *buf, uint32_t len);
static int32_t board_store_write(void *ctx, uint32_t off, const void *buf, uint32_t len);
static int32_t board_store_erase(void *ctx, uint32_t off, uint32_t len);
static const axk_slot_io_t s_param_io = { board_store_read, board_store_write, board_store_erase, &s_param_region };
static const axk_slot_io_t s_state_io = { board_store_read, board_store_write, board_store_erase, &s_state_region };

/* 2) 实例（静态）与初始化 */
static axk_param_t  g_param;
static axk_state_t  g_state;
static axk_console_t g_console;
static axk_logdump_t g_log;
axk_param_init(&g_param, &s_param_io, &param_cfg);   /* keys/nkeys/sector_bytes/schema_ver=1/migrate=NULL */
axk_state_init(&g_state, &s_state_io, &state_cfg);   /* sector_bytes */
axk_logdump_init(&g_log);
/* console：write 回调把文本塞进通道（UART 或 link 发送缓冲），be 填对象指针 */
axk_console_init(&g_console, my_write, my_ctx, &be); /* be.state=&g_state; be.param=&g_param; ... */
```

- 通道收到字节 → 在回调之外 `axk_console_feed(&g_console, data, len)`（line 以 `\n` 结尾）。
- 输出：`write` 回调（非阻塞）；输出经 link 回传时，按 [console-logdump-contract.md](console-logdump-contract.md) §四 的
  回环方式（收齐命令 → feed → 输出攒缓冲 → `axk_link_begin/send/end`）。
- `logdump` 命令：`axk_console_register(&g_console, "logdump", cmd_logdump, &g_log)`，由消费仓的胶水命令实现。

### 上板测试用的最小胶水（示例，属产品仓代码，不属内核）

```c
/* 扩展命令：setp <key> <HEX>（值长度按键表），commitp 落盘；setstate <idle|run|fault>；commitst */
static int32_t cmd_setp(axk_console_t *c, const char *args, void *ctx) {
    axk_param_t *p = (axk_param_t *)ctx;
    /* 按产品自己的键表把 <key> <HEX> 解析成字节，调 axk_param_set(p, key, val, len) */
    return axk_param_set(p, key, val, len);   /* 失败时输出 error: ... 并 return AXK_ERROR */
}
static int32_t cmd_commitp(axk_console_t *c, const char *args, void *ctx) {
    (void)c; (void)args;
    return axk_param_commit((axk_param_t *)ctx);   /* 失败时输出 error: commit failed\n */
}
/* 同理：cmd_run → axk_state_transition(&st, AXK_STATE_RUN, 0)；cmd_fault → transition(FAULT, diag)；
   cmd_commitst → axk_state_commit(&st)；cmd_log → axk_logdump_append(&g_log, args, strlen(args))
   注册：axk_console_register(&g_console, "setp", cmd_setp, &g_param) 等 */
```

> 也可以不加命令，让产品仓调试代码直接调 API；但 `console` 的输出断言仍需能触发。

---

## 四、测试用例与期望（逐条打勾）

### A. param 掉电保持

| # | 操作 | 期望 |
|---|---|---|
| **A1** | 改 k1 为新值（`axk_param_set`），**不 commit**，读回 | 读回 RAM 新值；`param` 首行 `source/seq` 不变；重启后回到旧值（未提交丢失） |
| **A2** | `axk_param_commit` → `param` → 断电重启 → `param` | commit 后 `param source=1 seq=1 degraded=0`（首次写 A）；重启后值仍是新值，`source=1 seq=1` |
| **A3** | 再改 k2 并 `commit` → 重启 | `source=2 seq=2 degraded=0`（A/B 交替）；两键值都对 |
| **A4** | 同值再 set、commit | 无擦写（可看 Flash 写计数/或耗时无变化）；`source/seq` 不变 |

console `param` 输出格式（逐字，`\n` 结尾）：
```
param source=1 seq=1 degraded=0
key=1 len=2 value=AABB
key=2 len=4 value=10203040
```
（`value` 为大写 HEX，无分隔；键值按键表顺序，每键一行。）

### B. state 恢复关机前状态

| # | 操作 | 期望 |
|---|---|---|
| **B1** | `transition(RUN)` → `set_boot_ok(7)` → `commit` → 断电重启 → `state` | `state phase=run last_diag=0 boot_ok=7 source=1 seq=1 degraded=0`（**不是 idle**） |
| **B2** | 重启后 `transition(FAULT, diag=4)` → `set_boot_ok(8)` → `commit` → 重启 → `state` | `state phase=fault last_diag=4 boot_ok=8 source=2 seq=2 degraded=0` |
| **B3** | 非法迁移：FAULT 下 `transition(RUN)`；IDLE 下 `transition(IDLE)` | 返回 `AXK_ERROR`，`state` 输出状态不变；随后 commit 为 no-op（无写） |
| **B4** | `transition(IDLE)` **不 commit** → 断电重启 | 仍为关机前最后一次 commit 的状态（未提交改动丢失） |

`state` 输出格式：`state phase=<idle|run|fault> last_diag=<十进制> boot_ok=<十进制> source=<0|1|2> seq=<十进制> degraded=<0|1>`

### C. 坏份回退

| # | 操作 | 期望 |
|---|---|---|
| **C1** | 两次 commit 后（A、B 都有效），人为把当前活跃份的载荷翻 1 位（或写坏头）→ 重启 → `param`/`state` | 回退到另一份的旧值；`degraded=1`（`source` 指向回退份）；之后一次 commit 修好坏份，`degraded=0` |
| **C2** | 两份都写坏 → 重启 | `param` 为默认值、`state phase=idle`；`source=0 degraded=1`；`init` 仍返回 `AXK_OK` |
| **C3** | 空 Flash 首启 | `param` 默认值，`source=0 seq=0 degraded=0`；`state phase=idle boot_ok=0 source=0 seq=0 degraded=0` |

### D. console 解析与内建命令

| # | 操作 | 期望 |
|---|---|---|
| **D1** | 逐条发 `help`、`state`、`param`、`slot`、`diag`、`link` | 输出与 [console-logdump-contract.md](console-logdump-contract.md) §三 的格式逐字一致；`help` 首行 `built-in: help state param slot diag link`，第二行 `custom: (none)` 或 `custom: <扩展名...>` |
| **D2** | `help x`；`nope`；发一行 >128 字节后接 `help` | `error: unexpected argument`；`error: unknown command: nope`；超长行输出 `error: line too long` 且**下一行仍正常执行** |
| **D3** | 后端未接线时发 `state` | `error: state not attached`（`param/slot/diag/link` 同理） |
| **D4** | 把 `help\n` 拆成多次 feed、`he\0lp\n`、空行 `   \n`、只 feed `help`（不换行） | 前三种都执行为 help（NUL 被忽略、空行忽略）；最后一种**不执行**（无换行不触发） |
| **D5** | 注册扩展命令（如 `logdump`、`setp`），再 `help`；重名/覆盖内建/第 5 个注册 | `help` 第二行列出扩展名；重名/覆盖内建/表满一律返回 `AXK_ERROR` |

`diag` 输出格式：`diag uptime_ms=<n> heartbeats=<n> misses=<n> check_runs=<n> check_fails=<n> faults=<n> last_fault=<n> healthy=<0|1>`
`link` 输出为两行：`link rx_bytes=.. rx_blocks=.. rx_eot=.. rx_crc_err=.. rx_blk_err=.. rx_desync_bytes=.. rx_short_events=..` 与
`link tx_blocks=.. tx_bytes=.. tx_partial=.. tx_err=.. tx_xfers=.. rx_xfers_ok=.. rx_xfers_bad=.. rx_xfer_gaps=..`
`slot` 输出：`slot active=<0|1|none>`，随后 `slot idx=0 state=<0..3> seq=<n> tries=<n>`、`slot idx=1 ...`（state：0=EMPTY 1=PENDING 2=VALID 3=BAD）。

### E. logdump

| # | 操作 | 期望 |
|---|---|---|
| **E1** | `axk_logdump_append` 写 3 行短文本（无换行）；`snapshot` 到 ≥ 缓冲区（建议 `AXK_LOGDUMP_BUF_BYTES + 64`） | 快照文本为 `行1\n行2\n行3\n`（最旧→最新）；`status.records=3`；`truncated=0` |
| **E2** | 追加 1 行 >128 字节 | `status.truncated_lines` 加 1，`text_bytes_total` 只加 128；快照中该行恰 128 字节 + `\n` |
| **E3** | 连续追加直到缓冲溢出（例如每行 126 字节 × 9 行） | 第 9 行挤出最旧行：`records=8`、`bytes=1024`、`dropped_lines=1`；快照为最新 8 行、顺序正确、无半行 |
| **E4** | `snapshot` 给不足容量（如 8、7、2、0）、`out=NULL,cap=0`；连续两次 snapshot | 只拷**完整行**：容量 8/7 → 前两行（6 字节）+ `truncated=1`；容量 2 → 0 字节 + `truncated=1`；`cap=0/out=NULL` → `out_len=0` 且 `truncated` 指示有无内容；两次快照一致（不修改缓冲） |
| **E5** | `clear` | `status` 全部计数归零，快照为空、`truncated=0` |

`status` 字段：`records`、`bytes`、`lines_total`、`text_bytes_total`、`dropped_lines`、`truncated_lines`。
**"导出不阻塞业务任务"**：`snapshot` 是一次有界拷贝（≤1024 字节 + 每行 1 字节换行），不回调、不等待；实测可在业务循环里周期调用。

### F. link 回环（PC ↔ 设备 console）

| # | 操作 | 期望 |
|---|---|---|
| **F1** | PC 经 `axk_link` 发 `state\n`（作为一次传输载荷）；设备收齐 → `axk_console_feed` → 输出经 `axk_link` 回传；PC 收齐、看结算 | 响应文本与 B1 的 `state` 行一致；PC 结算 **`AXK_LINK_XFER_OK`**（reason=0），`got_len` = 响应字节数 |
| **F2** | 同理发 `logdump\n`（`logdump` 为消费仓注册的扩展命令；快照先有 ≥1 行） | 响应为快照文本（每行 `\n` 结尾）；结算 OK、长度一致 |

回环参考实现：`tests/test_console.c` 的 `case_link_roundtrip()`（内存线路版，板级只需把线路换成真实
`axk_port.chan_*` / USB-CDC）。注意：**`axk_link` 的 block 回调里只做拷贝，`feed` 在回调外调**。

> **link 接线实测提醒（2026-12-15）**：带元数据的传输里，**元数据块不交付 `on_block`**
> （由 `axk_link` 内部解析并计入结算；`on_block` 只收数据块，`rx_blocks` 统计则含元数据块）。
> 因此 console 的载荷缓冲**不能靠"元数据块到达"来清空**——按新传输首个数据块（或 `on_xfer`
> 结算回调）切换/清空。详见 [host-link.md](host-link.md) §四"回调契约"与 §十一 第 5 条。

---

## 五、记录表（可复制填写）

| # | 期望摘要 | 实测 | 通过 |
|---|---|---|---|
| A1 | 未 commit 不持久化 | | ☐ |
| A2 | 首次 commit → `source=1 seq=1` 重启保持 | | ☐ |
| A3 | 第二次 commit → `source=2 seq=2` 重启保持 | | ☐ |
| A4 | 同值 set/commit 不写盘 | | ☐ |
| B1 | RUN+boot_ok=7+commit，重启仍 run | | ☐ |
| B2 | FAULT→重启保留 phase/fault diag/boot_ok | | ☐ |
| B3 | 非法迁移被拒且不改状态 | | ☐ |
| B4 | 未 commit 迁移重启丢失 | | ☐ |
| C1 | 单份坏 → 回退 + degraded=1；commit 修复 | | ☐ |
| C2 | 两份坏 → 默认值/IDLE + degraded=1 | | ☐ |
| C3 | 空 Flash 首启为默认值 / IDLE / degraded=0 | | ☐ |
| D1 | 6 条内建命令输出逐字一致 | | ☐ |
| D2 | 参数错误/未知命令/超长行/恢复 | | ☐ |
| D3 | 未接线 → `not attached` | | ☐ |
| D4 | 分片/NUL/空行/无换行不执行 | | ☐ |
| D5 | 扩展命令注册/重名/表满/help 列出 | | ☐ |
| E1 | 快照顺序与换行 | | ☐ |
| E2 | 超长行截断 + truncated_lines | | ☐ |
| E3 | 溢出挤最旧行 + dropped_lines | | ☐ |
| E4 | 快照只拷完整行 + truncated 标志 + 无副作用 | | ☐ |
| E5 | clear 归零 | | ☐ |
| F1 | link 下发 state → 响应一致、结算 OK | | ☐ |
| F2 | link 下发 logdump → 快照响应、结算 OK | | ☐ |

> **观测点建议**（本次上板验证有效）：在产品仓自己的 Flash 读/写/擦回调里加 `writes`/`erases`
> 计数（只作测试观测、不进内核），A4（同值 set/commit）与 B3（非法迁移后 commit）的 no-op
> 就能用"计数增量 0"直接证明，比只看 `source/seq` 更硬。

失败时请附：控制台原始输出（逐字节，含 `\n`）、`axk_param_status` / `axk_state_status` 的 `source/seq/degraded`、对应区 Flash 前 24 字节头（HEX）、复现步骤；若为回环失败再加 `link stats` 两行。

---

## 六、排障速查

| 现象 | 先查 |
|---|---|
| 重启值丢失 | 有没有 `commit`（`status` 的 seq/source 是否变过）；`sector_bytes` 是否够、对齐；`axk_param_init` 是否成功返回 |
| `init` 成功但 `degraded=1` | 一份头/载荷坏或读失败；看 `source` 落到了哪份、Flash 前 24 字节头 |
| 状态重启变 idle | 最后一次 `commit` 是否成功；`schema_ver` 固定 1、载荷固定 8 字节；`reserved` 必须 0 |
| console 没输出 | `write` 回调返回 OK 吗（看 `write_errors`）；命令是否带 `\n`；是否在 link 回调里 feed |
| 命令输出被截/乱 | feed 是否分片乱序调用；`write` 回调是否阻塞；是否在中断里 feed |
| `logdump` 快照乱 | 是否单生产者（业务任务 append 与导出并发）；行是否含 `\n`（按行传入，不含换行） |

---

## 七、已知边界（不是缺陷，按设计）

- console 内建命令**只读**；改参数/切状态/重启由消费仓注册扩展命令或调试代码触发；
- 未 commit 的改动掉电丢失（param/state 都是显式 `commit` 语义）；
- param 值模型 A（定长槽）：单值 ≤32 B、≤16 键；超长文本不是本版能力（升级 schema 走 `axk_param_migrate_fn`）；
- logdump 单行 ≤128 B、缓冲 1024 B（溢出挤最旧行并计数）；不持久化、不格式化日志；
- 单生产者、任务上下文调用、内核不加锁；`write` 回调必须非阻塞；
- **"重启"口径**：本次上板用 RTS 硬件复位（芯片从 Flash 重新启动），只证明"重启后从 Flash
  重载"；**不等价于真实拔电**，未覆盖断电保持时间、写/擦过程中掉电、欠压——需要时按
  `docs/pending-hardware-tests.md` 的补充项补测；
- 本轮 slot 区只用于 console `slot` 命令（EMPTY），未做程序槽写入/切换（不在 M5/M6 判据内）；
- 上板烧录/调试串口/物理拔插等执行与回执归产品仓；本仓只提供判据与主机用例（`test_param.c` / `test_state.c` /
  `test_persist.c` / `test_console.c` / `test_logdump.c`），上板结果若与判据不符请回传差异。
