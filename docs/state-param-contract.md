# 掉电保存契约：`service/state` + `service/param`

> 状态：**v1.0 冻结（2026-12-14）**；按用户拍板实现（内核 `M5` 已完成，随 `beta-v0.0.26` 出）。
> 范围：M5（[dev-plan.md](dev-plan.md)）｜ 相关：`axk_slot_io_t`（[axk_slot.h](../include/axk/service/axk_slot.h)）、`axk_common` CRC
> 一句话：**内核只管"存什么、怎么校验、写坏怎么办"；Flash 的读/写/擦由消费仓实现，操作接口直接复用 `axk_slot_io_t`。**

**拍板记录（2026-12-14）**

| # | 决策 | 落点 |
|---|---|---|
| D1 | **直接复用 `axk_slot_io_t`**（不新开 `axk_store_io_t`） | §二、§四、§五、§七 |
| D2 | **state 恢复关机前的状态**（读回上次 commit 的 `phase/last_diag/boot_ok`） | §五、§六（P11） |
| D3 | **内核不做 OTA** → 状态只留 `IDLE/RUN/FAULT`，无 `UPGRADE` | §五 |
| D4 | **内核给出所需空间**，产品分区表自行评估 | §八 |
| D5 | **值模型 A（定长槽）+ 迁移 M1（内核检测 `schema_ver` → 调消费仓回调）** | §四、§九 |
| D6 | 单生产者、任务上下文调用、内核不加锁（默认假设，无并发访问需求时成立） | §二、§七 |

---

## 一、职责边界

| 归本仓（内核） | 归消费仓（产品仓 / 板级） |
|---|---|
| 持久化镜像格式（头、CRC、序号、版本） | **`axk_slot_io_t` 三个回调的实现**：read/write/erase 映射到 SDK Flash 驱动/分区 |
| A/B 两份交替写入、写序、掉电半写判定 | 分区表里划出状态区与参数区（各 2 个擦除扇区，大小见 §八） |
| 启动扫描、选最新有效份、坏份回退 | 扇区字节数、区域基址（放进 `ctx`） |
| 默认值、键表、**版本迁移流程（M1）** | 参数键表定义、**迁移回调的实现**（`axk_param_migrate_fn`） |
| 状态机迁移表、非法迁移拒绝、恢复点 | 何时调用 `commit`（状态迁移后/心跳后等） |
| 全部纯逻辑测试（RAM/故障注入桩） | 真实 NOR 擦写特性、去抖、磨损均衡（驱动/产品层） |

**内核不碰 Flash 驱动、不做 OTA、不做磨损均衡**（OTA 整体归产品仓，2026-12-14 已定）。

---

## 二、操作接口（消费仓实现）——直接复用 `axk_slot_io_t`

定义在 `include/axk/service/axk_slot.h`，**不新增类型**：

```c
typedef struct axk_slot_io {
    int32_t (*read)(void *ctx, uint32_t off, void *buf, uint32_t len);
    int32_t (*write)(void *ctx, uint32_t off, const void *buf, uint32_t len);
    int32_t (*erase)(void *ctx, uint32_t off, uint32_t len);
    void    *ctx;
} axk_slot_io_t;
```

state 与 param 各传一份 `axk_slot_io_t`；`ctx` 里放各自区域基址（或不同回调），`off` 相对**本镜像区域起点**：

| # | 对消费仓实现的要求 | 说明 |
|---|---|---|
| S1 | 同步完成、任务上下文调用 | 内核不加锁；禁止在中断里调用本模块（单生产者） |
| S2 | `off` 相对"本镜像区域起点" | 状态区/参数区各自一个区域，由消费仓在 `ctx` 里区分基址 |
| S3 | `write` 只写已擦除区域，不跨扇区 | 内核保证发起时目标扇区已擦除；可按编程粒度分批，失败须 `AXK_ERROR` |
| S4 | `erase(off, len)` 对齐擦除粒度 | 内核按 `cfg.sector_bytes` 整扇区擦除；`sector_bytes` 必须是擦除粒度整数倍 |
| S5 | 读失败/越界必须返回错误 | 不允许把垃圾数据当成功（内核仍会用 CRC/格式校验兜底） |
| S6 | 写失败时介质内容不确定 | 内核算头 + CRC + 写序已能识别并回退旧份；消费仓不需要事务 |

---

## 三、镜像格式（每份副本 = 1 个擦除扇区，共 A/B 两份）

小端布局，头部 24 字节（头 + 载荷；`payload_len ≤ sector_bytes - 24`）：

```
偏移  长度  字段            说明
 0     4   magic           'AXKP'（0x504B5841，小端）
 4     1   ver             = 1
 5     1   flags           bit0=1 VALID（提交点）；其余保留必须 0
 6     2   payload_len     ≤ sector_bytes - 24
 8     4   seq             每次成功提交 +1；比较按 32 位有符号差值（回绕安全），相等取 A
12     4   payload_crc     CRC32(payload)
16     2   schema_ver      载荷结构版本（迁移用）
18     2   reserved        = 0
20     4   hdr_crc         CRC32(偏移 0..19)
24     ... payload
```

**写序**（`axk_persist_commit`）：

1. 选**非当前**份（A/B 交替；无有效份时从 A 开始）；
2. `erase(sector)`；
3. `write(payload, off=24)`；
4. `read` 回读**逐字节比对**（不一致/读失败 → 失败，不写头）；
5. **最后写 24 字节头** = 提交点。

任何一步失败/掉电：该份头不合法 → 启动扫描忽略它，旧份仍有效；无须事务日志与额外扇区。
`seq` 新值 = `当前 seq + 1`（32 位回绕）；相等时启动取 A。成功提交后 `degraded` 清零。

**启动扫描**（`axk_persist_probe` + CRC32）：头合法（magic/ver/flags/hdr_crc/payload_len）、
`flags.VALID=1`、`payload_len` 不超界，再校验载荷 CRC 与内容合法性 → 取合法且 seq 较新者；
某份坏或某次读失败 → 该份无效并置 `degraded=1`（init 仍返回 `AXK_OK`，保证开机可用）；
两份都不合法 → 参数默认值、状态 `IDLE`，`source=0`、`degraded=1`。

`degraded` 语义：**1 = 有一份损坏或探测读失败**（头部非空但非法、CRC 不符、校验不过）；
空白扇区不算损坏。成功 commit 会覆盖掉坏份并把 degraded 清零。

---

## 四、`service/param` 契约（已实现，头文件 [axk_param.h](../include/axk/service/axk_param.h)）

**值模型（A 定长槽）**——已定：

| 项 | 值 | 说明 |
|---|---|---|
| 最大键数 `AXK_PARAM_MAX_KEYS` | 16 | 超了 `init` 返回 `AXK_ERROR`（编译期容量，不动态分配） |
| 单值最大 `AXK_PARAM_VAL_MAX` | 32 字节 | 数值/枚举/字符串/二进制都按字节；内核不解释语义 |
| 每条 `AXK_PARAM_ENTRY_BYTES` | 4 + 32 = 36 | `key(u16 LE)+len(u8)+reserved(u8)+value[32]`（不足补 0） |
| 载荷上限 `AXK_PARAM_PAYLOAD_MAX` | 16×36 = 576 | 必须 ≤ `sector_bytes - 24` |
| 默认 `schema_ver` | 1 | `cfg.schema_ver = 0` 时取该值 |

**键表**（消费仓静态表，生命周期须长于实例）：`{ key(u16, 写入后永不复用), len(u16 ≤ 32), def(可为空=全 0) }`；
`nkeys` 必须 1..16，键 id 不得重复。

**API**（完整注释见头文件）：

```c
int32_t axk_param_init(axk_param_t *p, const axk_slot_io_t *io, const axk_param_cfg_t *cfg);
int32_t axk_param_get(const axk_param_t *p, uint16_t key, void *out, uint32_t cap, uint32_t *out_len);
int32_t axk_param_set(axk_param_t *p, uint16_t key, const void *val, uint32_t len);
int32_t axk_param_commit(axk_param_t *p);
int32_t axk_param_reset_defaults(axk_param_t *p);   /* 仅 RAM，需 commit */
int32_t axk_param_factory_reset(axk_param_t *p);    /* 擦 A/B 两扇区 + RAM 默认值 */
int32_t axk_param_status(const axk_param_t *p, uint8_t *source, uint32_t *seq, uint8_t *degraded);
```

`cfg`：`{ keys, nkeys, sector_bytes, schema_ver, reserved, migrate }`。
实例 `axk_param_t` 约 **1.2 KB**（当前值缓冲 + 读/迁移暂存各 576 B），必须静态分配。

**语义**：
- `set` 只改 RAM（`dirty`），**不自动落盘**；掉电丢的是未 commit 的改动；
- 同值 `set` 不置 `dirty`，`commit` 无改动时不产生任何写/擦（no-op）；
- `commit` 失败：旧份仍有效、RAM 值与 `dirty` 不变，可重试；
- `get`/`set` 未知键、长度不符、空指针一律 `AXK_ERROR`；
- `init`：头合法且内容不符/版本无法迁移 → 该份无效（`degraded=1`）并尝试另一份/默认值；
  io 读失败同样按该份无效处理，`init` 仍返回 `AXK_OK`。

**版本迁移（M1，已定）**：

```c
typedef int32_t (*axk_param_migrate_fn)(uint16_t from_ver, const uint8_t *old_payload,
                                        uint32_t old_len, uint8_t *out_payload,
                                        uint32_t out_cap, uint32_t *out_len);
```

内核发现 `hdr.schema_ver ≠ cfg.schema_ver` → 校验旧载荷 CRC → 调回调 → **校验输出**（长度必须为
`nkeys × 36`、逐条 `key/len` 与当前键表一致）→ 加载并把 `dirty` 置 1（下次 `commit` 按新版本落盘）。
回调为空、回调返回错误、输出不符 → 该份按无效处理（回退另一份或默认值），不修改旧镜像。
旧载荷长度 > 576 → 该份无效。

---

## 五、`service/state` 契约（已实现，头文件 [axk_state.h](../include/axk/service/axk_state.h)）

**状态**：`IDLE(0) / RUN(1) / FAULT(2)`；**无 `UPGRADE`**（内核不做 OTA）。

**迁移合法性表**（非法迁移 `AXK_ERROR` 且不改状态；自迁移也不允许）：

| 从 \ 到 | IDLE | RUN | FAULT |
|---|---|---|---|
| IDLE | — | ✓ | ✓ |
| RUN | ✓ | — | ✓ |
| FAULT | ✓ | — | — |

**API**：

```c
typedef struct axk_state_snap {
    uint8_t  phase;      /* IDLE/RUN/FAULT */
    uint8_t  last_diag;  /* 进入 FAULT 时记录 */
    uint16_t reserved;   /* 0 */
    uint32_t boot_ok;    /* 连续正常启动/心跳计数，由消费仓更新 */
} axk_state_snap_t;      /* 落盘载荷 = 8 字节小端 */

typedef struct axk_state_cfg { uint32_t sector_bytes; } axk_state_cfg_t;

int32_t axk_state_init(axk_state_t *st, const axk_slot_io_t *io, const axk_state_cfg_t *cfg);
int32_t axk_state_get(const axk_state_t *st, axk_state_snap_t *out);
int32_t axk_state_transition(axk_state_t *st, uint8_t to, uint8_t diag); /* FAULT 时记 last_diag */
int32_t axk_state_set_boot_ok(axk_state_t *st, uint32_t boot_ok);         /* 只改 RAM */
int32_t axk_state_commit(axk_state_t *st);                               /* dirty 才写 */
int32_t axk_state_status(const axk_state_t *st, uint8_t *source, uint32_t *seq, uint8_t *degraded);
```

**掉电恢复（D2）**：`init` 读到合法恢复点 → **原样恢复关机前的 `phase/last_diag/boot_ok`**
（`RUN` 重启后仍是 `RUN`）；无合法恢复点 → `IDLE/NONE/0`。`RUN` 下是否立即执行程序由产品
T1 任务按恢复后的状态决定（内核只恢复状态值）。`commit` 时机由产品决定（每次迁移后/心跳后）。
状态载荷固定 8 字节、`schema_ver` 固定 1，**版本不符按无效处理**（无迁移回调）。
`axk_state_t` 很小，可静态分配；同样单生产者。

---

## 六、掉电/故障判据与覆盖（P1–P11）

| # | 注入点 | 期望 | 覆盖 |
|---|---|---|---|
| P1 | 空介质（全 0xFF） | `init` 成功，参数默认值、状态 IDLE；`source=0`、`degraded=0` | `param`/`state` 用例 |
| P2 | 正常 `commit` 后断电重启 | 读回新值（参数/恢复点一致，状态 = 关机前）；`source` 指向新份 | `param`/`state` 用例 |
| P3 | 写载荷一半掉电（写一半后报错） | 重启仍是旧值；不允许"半个新值" | 断电扫描（`partial=1`） |
| P4 | 头写一半/尚未写就掉电 | 该份头非法 → 忽略；旧份生效 | 断电扫描（budget 0..3 × partial 0/1） |
| P5 | 擦除后未写就掉电 | 该份全 0xFF → 忽略；旧份生效 | 断电扫描 |
| P6 | 任一份翻 1 bit（CRC 不符） | 回退另一份（`degraded=1`）；下次 `commit` 重建坏份并清 degraded | `case_corrupt_one` / state 坏份用例 |
| P7 | 两份都坏 | 参数默认值 / 状态 IDLE；`source=0`、`degraded=1` | `case_corrupt_both` / state 两份坏 |
| P8 | `read`/`write`/`erase` 返回错误 | `commit` 报错、旧值仍可读；故障消除后重试成功 | 断电扫描 + 读失败/回读失败用例 |
| P9 | `seq` 跨 2^32 回绕 | 仍能选出更新的一份；同 seq 选 A | `case_seq_wrap`（param 与 state） |
| P10 | **每一个写/擦操作点**前后断电 | `commit` 成功→新值，失败→旧值；无第三种结果 | 断电扫描 `budget=0..3 × partial=0/1` |
| P11 | 状态跨断电恢复 | 重启后 `phase/last_diag/boot_ok` 必须等于最后一次 commit 的值；未 commit 的改动丢失 | `test_state.c` 的恢复与断电扫描 |

**测试文件（内核仓，全部可在主机上跑）**：
- `tests/axk_store_stub.h`：RAM 后端模拟 NOR —— **写前必擦**（目标字节非 0xFF 直接报错）、擦除置 0xFF、
  按预算对写/擦/读注入失败或"半写/半擦"，`corrupt_read` 模拟回读不一致；
- `tests/test_param.c`：P1–P10 + 迁移 M1 + 回绕 + 边界参数；
- `tests/test_state.c`：P11 + 3×3 迁移表全组合 + 坏份/回绕 + 断电扫描；
- `tests/test_persist.c`：镜像层白盒（头字段全部非法分支、探测、`seq` 比较、commit 参数校验与写序）。

镜像层实现：`src/components/service/persist/axk_persist.c` + `include/axk/service/axk_persist.h`
（内核共享头，内核只允许 include `axk/...`；不建议消费仓直接调用）。

**验证结果（2026-12-14）**：ctest linux 38 / sim 29 / E1 34 / TSan 38（0 race）/ Windows 31 全绿；
覆盖率：`axk_persist.c` 100%、`axk_param.c` 98.6%、`axk_state.c` 99.3%、全仓 96.7%（门槛 95%）。

---

## 七、消费仓接线（最小）

```c
/* 消费仓实现：读/写/擦映射到自己的 Flash 驱动/分区（与 axk_slot_io_t 同形，直接复用） */
static int32_t board_store_read(void *ctx, uint32_t off, void *buf, uint32_t len)  { /* flash read */ }
static int32_t board_store_write(void *ctx, uint32_t off, const void *buf, uint32_t len) { /* flash write */ }
static int32_t board_store_erase(void *ctx, uint32_t off, uint32_t len) { /* flash erase */ }

static const axk_slot_io_t s_param_io = { board_store_read, board_store_write, board_store_erase, &s_param_region };
static const axk_slot_io_t s_state_io = { board_store_read, board_store_write, board_store_erase, &s_state_region };

static axk_param_t g_param;   /* 约 1.2 KB，必须静态/全局 */
static axk_state_t g_state;
```

分区表按 §八 给 state 与 param 各留 2 个擦除扇区（A/B）；`cfg` 里填键表（默认值）与 `sector_bytes`；
有版本升级时提供 `migrate` 回调、并让 `schema_ver` 随版本递增。消费仓不需要实现校验、写序、
回退、迁移流程——那些在内核。

---

## 八、所需空间（产品分区表自行评估）

内核只访问每个区域的 `[0, 2 × sector_bytes)`（A/B 各 1 个扇区）；要求
**`sector_bytes ≥ 24 + 载荷上限`** 且是消费仓擦除粒度的整数倍。

| 镜像 | 载荷上限 | 每份最小（24 头 + 载荷） | 扇区数 |
|---|---|---|---|
| state | 8 B（`axk_state_snap_t`） | **32 B** | 2（A/B） |
| param | `nkeys × 36`：16 键时 **576 B** | **600 B**（16 键时） | 2（A/B） |

| 消费仓擦除粒度 | state 每扇区 | param 每扇区（16 键） | 两区合计（2 扇区 × 2 区） |
|---|---|---|---|
| 256 B | 256 B | 768 B（600 → 3×256） | **2 KB** |
| 1 KB | 1 KB | 1 KB | **4 KB** |
| 2 KB | 2 KB | 2 KB | **8 KB** |
| 4 KB | 4 KB | 4 KB | **16 KB** |

`sector_bytes` 由消费仓在 `cfg` 里传（state/param 可不同）；键数或值上限改动后按公式重算。
**建议**：两个区都留 ≥ 4 KB 扇区（合计 16 KB）便于以后加键/扩值上限；具体由产品分区表定。

---

## 九、值模型与迁移选型记录（D5：A + M1）

| 方案 | 结论 | 理由 |
|---|---|---|
| **A 定长槽**（`key+len+value[32]`） | **选用** | 解析最简单、无游标越界；空间/耗时确定；按键 id 对齐，键表顺序变化不破坏旧镜像；A/B 写序与掉电判据容易钉死；阈值/开关/枚举/短字符串够用 |
| B TLV 变长 | 未选（将来长值需求再评估） | 省 Flash、可长值，但游标/边界风险与测试面更大、空间按最坏估 |
| C 固定结构体镜像 | 未选 | 产品差异会写死进内核；任何字段增删都要整包迁移，不能做通用 `service/param` |

迁移机制：**M1（内核检测 `schema_ver` → 调消费仓 `axk_param_migrate_fn`）**已选用——
迁移规则属产品，流程/校验/回退归内核。M2（消费仓在 init 后自迁移）与 M3（版本不符直接回默认）
未选用（M2 有开机窗口不一致，M3 升级会掉全部配置）。

---

## 十、仍待确认（非阻塞）

1. **并发**：按单生产者、任务上下文调用、内核不加锁实现（D6）。若产品需要多任务并发访问
   state/param，需另加互斥或改接口，请明确后再动。

---

## 十一、不在本契约内

- Flash 驱动 / 分区表 / 磨损均衡 / 写保护（产品仓）；
- OTA 与固件升级流程（产品仓；内核没有 `UPGRADE` 状态）；
- 损坏事件告警与上报通道（产品仓经日志/上位机处理）；
- 逻辑执行装配与无插件测试细节（见 [exec-pluginless-test-plan.md](exec-pluginless-test-plan.md)）。
