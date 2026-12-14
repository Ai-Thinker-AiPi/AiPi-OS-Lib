# 掉电保存契约：`service/state` + `service/param`

> 状态：**草案 v0.2（2026-12-14）**；v0.2 已把 4 项拍板写进正文（见下），剩余 1 项待评估决策（§九）。
> 范围：M5（[dev-plan.md](dev-plan.md)）｜ 相关：`axk_slot_io_t`（[axk_slot.h](../include/axk/service/axk_slot.h)）、`axk_common` CRC
> 一句话：**内核只管"存什么、怎么校验、写坏怎么办"；Flash 的读/写/擦由消费仓实现，操作接口直接用现成的 `axk_slot_io_t`。**

**本版拍板（2026-12-14）**

| # | 决策 | 落到本文 |
|---|---|---|
| D1 | **直接复用 `axk_slot_io_t`**，不新开 `axk_store_io_t` | §二、§四、§五、§七 |
| D2 | **state 恢复关机前的状态**（读回上次持久化的 phase/last_diag/boot_ok），不是默认 IDLE | §五、§六、§十 |
| D3 | **内核不做 OTA** → 状态只留 `IDLE/RUN/FAULT`，删掉 `UPGRADE` | §五 |
| D4 | **内核给出所需空间**，产品分区表自行评估留多少 | §八 |
| D5 | 值模型与迁移：**先评估优缺点再决定**（本轮未定） | §九 |

---

## 一、职责边界

| 归本仓（内核） | 归消费仓（产品仓 / 板级） |
|---|---|
| 持久化镜像格式（头、CRC、序号、版本） | **`axk_slot_io_t` 三个回调的实现**：把 read/write/erase 映射到 SDK Flash 驱动、片上/外部 Flash、文件或 RAM |
| A/B 两份交替写入、写序、掉电半写判定 | 在分区表/地址空间里划出状态区与参数区（各 2 个擦除扇区，大小见 §八） |
| 启动扫描、选最新有效份、坏份回退 | 扇区字节数、区域基址（放进 `ctx` 或分区表） |
| 默认值、键表、值校验、版本迁移策略 | 参数键表的定义（键 id、默认值、值长度） |
| 状态机迁移表、非法迁移拒绝、恢复点 | 何时保存恢复点（例如状态迁移后、故障后、周期保存） |
| 全部纯逻辑测试（RAM/故障注入桩） | 真实 NOR 的擦写特性、去抖、磨损均衡（属驱动/产品层） |

**内核不碰 Flash 驱动、不做 OTA、不做磨损均衡**（OTA 整体归产品仓，2026-12-14 已定）。

---

## 二、操作接口（消费仓实现）——直接复用 `axk_slot_io_t`

定义在 `include/axk/service/axk_slot.h`，**不新增类型**：

```c
typedef struct axk_slot_io {
    int32_t (*read)(void *ctx, uint32_t off, void *buf, uint32_t len);   /**< 读，off 相对槽区起点 */
    int32_t (*write)(void *ctx, uint32_t off, const void *buf, uint32_t len); /**< 写（擦后即可写） */
    int32_t (*erase)(void *ctx, uint32_t off, uint32_t len);            /**< 擦，按擦除粒度对齐 */
    void    *ctx;                                                        /**< 回调上下文 */
} axk_slot_io_t;
```

**复用方式**：state 与 param 各传一份 `axk_slot_io_t` 实例；`ctx` 里放各自的区域基址（或用不同
回调），`off` 相对**本镜像区域起点**。消费仓只需一套 `board_store_read/write/erase` 再配两个 ctx。

**对消费仓实现的硬要求**（内核按这些前提处理）：

| # | 要求 | 说明 |
|---|---|---|
| S1 | 同步完成、任务上下文调用 | 内核不加锁；禁止在中断里调用本模块 |
| S2 | `off` 相对"本镜像区域起点" | 状态区与参数区各自一个区域，由消费仓在 `ctx` 里区分基址 |
| S3 | `write` 只写已擦除区域，不跨扇区 | 内核保证发起时目标扇区已擦除；`write` 实现可按编程粒度分批，失败须返回 `AXK_ERROR` |
| S4 | `erase(off, len)` 对齐消费仓擦除粒度 | 内核按 `cfg.sector_bytes` 整扇区擦除；`sector_bytes` 必须是消费仓擦除粒度的整数倍 |
| S5 | 读失败/越界必须返回错误 | 不允许返回垃圾数据当成功（内核仍会校验 CRC，但不替驱动兜底） |
| S6 | 写失败时介质内容不确定 | 内核的写序 + CRC 已能识别并回退旧份；消费仓**不需要**实现事务 |

> 与 slot 的差异仅在于区域大小和内容：slot 的 `axk_slot_init` 会按 slot 布局读 2×16 KB；state/param
> 的 `cfg.sector_bytes` 由消费仓传入（见 §八），内核只访问 `[0, 2×sector_bytes)`。

---

## 三、镜像格式（每份副本 = 1 个擦除扇区，共 A/B 两份）

所有字段小端；头部 24 字节，载荷紧随其后：

```
偏移  长度  字段            说明
 0     4   magic           'A','X','K','P'（0x504B5841，小端）
 4     1   ver            镜像格式版本 = 1
 5     1   flags           bit0=1 有效数据；其余保留 0
 6     2   payload_len     载荷字节数（≤ sector_bytes - 24）
 8     4   seq             写入序号，每次成功写入 +1（启动取两份中合法且 seq 更大的）
12     4   payload_crc     CRC32(payload)（与 axk_crc32 同一实现）
16     2   schema_ver      载荷结构版本（= 键表/状态字段的版本，用于迁移）
18     2   reserved2       = 0
20     4   hdr_crc         CRC32(偏移 0..19 的 20 字节)
24     ... payload         长度 = payload_len
```

头部 24 字节作为"提交记录"写（`hdr_crc` 覆盖 0..19）；`payload_len` 必须 ≤ `sector_bytes - 24`，
启动扫描时据此判界，不允许依赖扇区容量猜长度。

**写入顺序（写坏的判定就是"头不合法"）**：

1. 选**非当前**的那份（A/B 交替）；没有合法份时固定从 A 开始；
2. `erase(sector)`；
3. `write(payload)` 到 `off=24`；
4. `read` 回读 payload 并 `CRC32` 比对（不一致 → 失败，不写头）；
5. 最后写 24 字节头部（`magic..hdr_crc`）——**头部写完才算提交**（`flags` bit0 置 1）。

任何一步失败或掉电：该份头部不合法/CRC 不符 → 启动扫描忽略它，另一份仍是旧的完整值。
不需要事务日志、不需要额外备份扇区。

**启动选择**：两份都验（magic、ver、flags、hdr_crc、payload_crc）→ 取合法且 seq 较大者；
一样大取 A。**两份都不合法**：参数用默认值、状态用初始值（并记录 `source=DEFAULT`）；
如果只是某一份坏，记录 `source=OTHER` 供上层诊断（是否修复写回由下次 `commit` 自然完成）。

---

## 四、`service/param` 契约

**值模型**：**待 §九 评估后定案**。当前草案按下表（定长槽）写，便于 §八 算空间；若评估改选变长
（TLV），载荷布局与 `VAL_MAX` 会变，§八 的空间公式同步按评估结论更新。

| 项 | 草案值 | 说明 |
|---|---|---|
| 最大键数 `AXK_PARAM_MAX_KEYS` | 16 | 超过则 `init` 失败（编译期表，不动态分配） |
| 单值最大 `AXK_PARAM_VAL_MAX` | 32 字节 | 数值/枚举用小端整数；字符串/二进制直接字节；**内核不解释语义** |
| 镜像最大载荷 | `AXK_PARAM_MAX_KEYS × (4 + AXK_PARAM_VAL_MAX)` = 576 字节（16 键时） | 必须 ≤ `sector_bytes - 24` |
| 载荷布局 | 按键表顺序的定长条目：`key(u16 LE) + len(u8) + reserved(u8) + value[AXK_PARAM_VAL_MAX]`（不足补 0） | 按 key 识别条目，键表顺序变化/删键也能迁移 |

**键表**由消费仓在 `init` 时传入（默认值 + 长度上限）：

```c
typedef struct axk_param_key {
    uint16_t key;        /**< 稳定键 id，写入镜像后永不复用 */
    uint16_t len;        /**< 值长度（字节），≤ AXK_PARAM_VAL_MAX */
    const uint8_t *def;  /**< 默认值（len 字节，可为空表示全 0） */
} axk_param_key_t;

typedef struct axk_param_cfg {
    const axk_param_key_t *keys;   /**< 默认值键表，不可为空 */
    uint32_t               nkeys;  /**< 键数，≤ AXK_PARAM_MAX_KEYS */
    uint32_t               sector_bytes; /**< 每个扇区字节数（≥ 24 + 最大载荷；对齐消费仓擦除粒度） */
} axk_param_cfg_t;
```

**API 草案**：

```c
/* 初始化：扫描 A/B，取最新合法份加载到 RAM；无合法份 → 默认值。
   io 直接复用 axk_slot_io_t；ctx 为消费仓区域基址。 */
int32_t axk_param_init(axk_param_t *p, const axk_slot_io_t *io, const axk_param_cfg_t *cfg);

/* 读/写 RAM 副本（不落盘）。未知键、长度不符一律 AXK_ERROR；set 不校验值的语义。 */
int32_t axk_param_get(const axk_param_t *p, uint16_t key, void *out, uint32_t cap, uint32_t *out_len);
int32_t axk_param_set(axk_param_t *p, uint16_t key, const void *val, uint32_t len);

/* 落盘：仅当有改动才写（A/B 交替）；失败返回 AXK_ERROR，旧份仍有效，RAM 值不变 */
int32_t axk_param_commit(axk_param_t *p);

/* 恢复默认值（仅 RAM，需 commit 才落盘）；factory 清两扇区 */
int32_t axk_param_reset_defaults(axk_param_t *p);
int32_t axk_param_factory_reset(axk_param_t *p);

/* 读镜像来源与状态（诊断/日志用） */
int32_t axk_param_status(const axk_param_t *p, uint8_t *source, uint32_t *seq, uint8_t *degraded);
/* source: 0=DEFAULT 1=A 2=B；degraded: 1=有一份损坏 */
```

**语义**：
- `set` 后**不自动落盘**：由调用方在合适时机 `commit`（避免频繁写 Flash）；掉电丢的是未 commit 的改动；
- `commit` 成功即返回后介质上可取到新值（消费仓 `write` 返回即落盘）；失败**不留半份有效数据**；
- `schema_ver` 不同的处理见 §九（迁移机制三选一，待评估决定）。

---

## 五、`service/state` 契约（状态机 + 恢复点）

**状态**：`IDLE(0) / RUN(1) / FAULT(2)`。**没有 `UPGRADE`**：内核不做 OTA，升级流程归产品仓，
产品在升级前把状态迁到 `IDLE` 或由产品自己停止调度即可。

**迁移合法性表**（非法迁移返回 `AXK_ERROR` 且不改状态）：

| 从 \ 到 | IDLE | RUN | FAULT |
|---|---|---|---|
| IDLE | — | ✓ | ✓ |
| RUN | ✓ | — | ✓ |
| FAULT | ✓ | — | — |

**API 草案**：

```c
typedef struct axk_state_snap {
    uint8_t  phase;      /**< 当前状态（axk_state_phase_t：IDLE/RUN/FAULT） */
    uint8_t  last_diag;  /**< 最近一次故障诊断码（axk_diag_t） */
    uint16_t reserved;
    uint32_t boot_ok;    /**< 连续正常启动/心跳计数（由消费仓更新） */
} axk_state_snap_t;

typedef struct axk_state_cfg {
    uint32_t sector_bytes;   /**< 每个扇区字节数（≥ 24 + sizeof(axk_state_snap_t)） */
} axk_state_cfg_t;

int32_t axk_state_init(axk_state_t *st, const axk_slot_io_t *io, const axk_state_cfg_t *cfg); /* 读恢复点 */
int32_t axk_state_get(const axk_state_t *st, axk_state_snap_t *out);   /* 只读快照 */
int32_t axk_state_transition(axk_state_t *st, uint8_t to, uint8_t diag); /* 按迁移表；非法拒绝 */
int32_t axk_state_commit(axk_state_t *st);   /* 把恢复点落盘（A/B 交替，同 §三） */
```

状态镜像的载荷 = `axk_state_snap_t`（8 字节，小端按字段顺序）；`schema_ver` 用于将来加字段。

**掉电恢复语义（按 D2）**：`init` 读到合法恢复点 → **state 就恢复成关机前的值**
（`phase/last_diag/boot_ok` 原样恢复，`RUN` 重启后仍为 `RUN`）；没有合法恢复点时才是 `IDLE/NONE/0`。
**状态的落盘时机由产品决定**：内核只提供 `axk_state_commit`；产品在每次状态迁移后或周期调用它。
`RUN` 下是否立即重新执行程序由产品的 T1 任务按恢复后的状态决定（内核只恢复状态值，不替产品启动调度）。

---

## 六、掉电/故障的判据（无硬件可全测）

| # | 注入点 | 期望 |
|---|---|---|
| P1 | 空介质（全 0xFF） | `init` 成功，参数为默认值、状态为 IDLE；`source=DEFAULT` |
| P2 | 正常 `commit` 后断电重启 | 读回**新值**（参数/恢复点一致，状态 = 关机前），`source` 指向新份 |
| P3 | 写 payload 一半掉电（`write` 只完成部分然后返回错误） | 重启仍是**旧值**（旧份有效）；不允许出现"半个新值" |
| P4 | 头部只写了一半就掉电 | 该份头校验失败 → 忽略；旧份生效；不崩、不卡死 |
| P5 | 擦除后未写就直接掉电 | 该份全 0xFF → 忽略；旧份生效 |
| P6 | 任意一份翻 1 bit（CRC 不符） | 回退另一份（`degraded=1`）；下次 `commit` 自然重建坏份 |
| P7 | 两份都坏 | 参数默认、状态 IDLE，不返回未初始化；`degraded=1` |
| P8 | `write`/`erase`/`read` 返回 `AXK_ERROR` | `commit` 返回错误，旧值仍可读；重试成功后可继续 |
| P9 | 序号回绕（`seq` 跨 2^32） | 仍能选出"较新"的一份（按无符号差值比较或显式回绕规则，冻结时定） |
| P10 | 全部掉电点扫描 | 对 `commit` 过程的每一次 `write`/`erase` 前后各注入一次"断电"（用桩记录操作序列逐点重放），P3–P5 不变式都成立 |
| **P11** | **状态跨断电恢复** | 关机前最后一个已 `commit` 的 state（含 phase、last_diag、boot_ok）在下次 `init` 后**完全一致**；没有 `commit` 过的变更丢失是预期行为（掉的是未提交的改动） |

**测试用桩**（内核仓提供 `tests/test_state_param.c`）：
- `axk_slot_io_t` 的 RAM 后端：模拟擦除粒度扇区，`erase` 填 0xFF，`write` 只能写已擦除单元
  （写前未擦 / 写已写过单元 → 直接返回 `AXK_ERROR`，把写序错误当场抓住）；
- 断电注入：桩在每个 `write`/`erase` 后返回错误并停止，重启时用同一块 RAM 再 `init`；
- 覆盖率门槛：新增行 ≥95%；`commit`/`init` 全分支（含 io 失败）走完。

---

## 七、消费仓要做的接线（最小）

```c
/* 消费仓（产品仓）实现：读/写/擦各自区域（与 axk_slot_io_t 完全同形，直接复用） */
static int32_t board_store_read(void *ctx, uint32_t off, void *buf, uint32_t len)  { /* flash read */ }
static int32_t board_store_write(void *ctx, uint32_t off, const void *buf, uint32_t len) { /* flash write */ }
static int32_t board_store_erase(void *ctx, uint32_t off, uint32_t len) { /* flash erase */ }

static const axk_slot_io_t s_param_io = { board_store_read, board_store_write, board_store_erase, &s_param_region };
static const axk_slot_io_t s_state_io = { board_store_read, board_store_write, board_store_erase, &s_state_region };
```

分区表按 §八 的空间要求给 state 与 param 各留 2 个擦除扇区（A/B）；
`axk_param_init(&p, &s_param_io, &cfg)`、`axk_state_init(&st, &s_state_io, &cfg)`。
消费仓不需要实现校验、写序、回退、迁移策略——那些在内核。

---

## 八、所需空间（供产品分区表自行评估）

内核只访问每个区域的 `[0, 2 × sector_bytes)`：A/B 各 1 个扇区。每份镜像 = 24 字节头 + 载荷，
所以要求 **`sector_bytes ≥ 24 + 载荷上限`**，且 `sector_bytes` 是消费仓擦除粒度的整数倍。

| 镜像 | 载荷上限（当前草案） | 每份最小字节数（头 + 载荷） | 所需扇区 |
|---|---|---|---|
| state | `sizeof(axk_state_snap_t)` = **8 B** | **32 B** | 2 个（A/B） |
| param | `AXK_PARAM_MAX_KEYS × (4 + AXK_PARAM_VAL_MAX)` = 16 × 36 = **576 B**（键数/值上限可调） | **600 B** | 2 个（A/B） |

**按常见擦除粒度算出的分区需求**（`sector_bytes` 取满足上表的最小粒度整数倍）：

| 消费仓擦除粒度 | state 每扇区 | param 每扇区 | **两个区合计**（2 扇区 × 2 区） |
|---|---|---|---|
| 256 B | 256 B | 768 B（600 → 3×256） | 2×(256+768) = **2 KB** |
| 1 KB | 1 KB | 1 KB | **4 KB** |
| 2 KB | 2 KB | 2 KB | **8 KB** |
| 4 KB | 4 KB | 4 KB | **16 KB** |

- `sector_bytes` 由消费仓在 `cfg` 里传（state 与 param 可不同，也可相同）；
- 若产品键数或单值上限改了，按公式重算：`每扇区 ≥ 24 + nkeys × (4 + VAL_MAX)`（定长槽模型）；
- 若改值为 TLV 变长（见 §九），容量按"实际已存键值总长 + 每项 4 字节头 + 头部"估算；
- **建议**：给两个区都留 ≥ 4 KB 扇区（合计 16 KB，4 个扇区），便于将来加键/改值上限；具体由产品分区表定。

---

## 九、值模型与迁移方案评估（待决策）

### 9.1 值存储形态

| 方案 | 优点 | 缺点 |
|---|---|---|
| **A 定长槽（当前草案）**：每项 `key(2)+len(1)+rsv(1)+value[VAL_MAX]` | 解析最简单、无游标越界风险；空间/时间可预测（R/W 一次到位）；按键 id 对齐，键表顺序变化不破坏旧镜像；测试桩容易做 | 小值也占 `4+VAL_MAX`；单值上限固定（当前 32 B，字符串/大块放不下）；改 `VAL_MAX`/`MAX_KEYS` 需升 `schema_ver` 并迁移（见 9.2） |
| **B TLV 变长**：`key(2)+type(1)+len(1)+value(len)` 顺序排列，以"条目数/总长"收尾 | 省 Flash（只存实际值）；单值可很长（字符串/证书/大参数）；加键不浪费 | 解析要游标+边界检查（越界/截断风险）；镜像大小不定、空间要按最坏估；测试面更大 |
| **C 固定结构体镜像**（无 key，直接按字段顺序存整个 struct） | 读写最直接；迁移=新旧 struct 对比 | 任何字段增删都改 `schema_ver`、旧镜像只能整包迁移；产品差异大时内核无法通用（键表/长度写死内层）；不适合作为通用 `service/param` |

**倾向**：A（通用定长槽）足以覆盖当前"阈值/开关/枚举/短字符串"类参数；**B 作为将来需要长值时再评估**；
C 不作为通用接口。

### 9.2 版本迁移机制（针对 A 或 B 都适用）

| 方案 | 优点 | 缺点 |
|---|---|---|
| **M1 内核检测版本差异 → 调消费仓回调** `axk_param_migrate(old_ver, old, old_len, out, cap, &new_len)` | 迁移规则（产品相关）留给消费仓，内核只管流程与校验；失败可统一回退默认值 | 回调契约要定义（旧/新缓冲区、长度、失败语义）；内核与消费仓接口多一处 |
| **M2 消费仓在 `init` 后自行迁移**（内核只给原始载荷读取 + 替换写） | 内核最简单 | 消费仓容易忘；开机到迁移之间状态不一致（RAM 已默认但 Flash 还是旧版）；失败时半迁移更难说清 |
| **M3 不迁移，版本不符直接回退默认值** | 零成本、最安全 | 升级一次掉全部用户配置，不可接受（除首次实现来不及） |

**倾向**：M1（内核负责流程、消费仓提供迁移函数）；M3 仅作为 M1 未实现时的兜底。
**待你拍板**：A/B/C 与 M1/M2/M3 各选一个（或组合，如 A+M1），我据此冻结 v1.0 后开工 M5。

---

## 十、仍待确认项

1. **值模型与迁移**（§九）：选型 A/B/C + 迁移机制 M1/M2/M3。
2. **并发与调用上下文**：io 回调与 state/param API 只在任务上下文调用、不加锁（单生产者）——
   上一版未反对，本版先按**单生产者、任务上下文**写；若产品要多任务并发访问，需要加互斥或改设计，请明确。

> 已关闭：D1 接口复用 `axk_slot_io_t`；D2 状态恢复关机前状态；D3 不设 UPGRADE 状态（内核不做 OTA）；
> D4 空间给出公式与示例（§八）。

---

## 十一、不在本契约内

- Flash 驱动 / 分区表 / 磨损均衡 / 写保护（产品仓）；
- OTA 与固件升级流程（产品仓；内核没有 `UPGRADE` 状态）；
- 损坏事件的告警与上报通道（产品仓经日志/上位机处理）；
- 逻辑执行装配与无插件测试的细节（见 [exec-pluginless-test-plan.md](exec-pluginless-test-plan.md)）。
