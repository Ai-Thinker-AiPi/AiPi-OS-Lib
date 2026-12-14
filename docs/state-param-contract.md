# 掉电保存契约草案：`service/state` + `service/param`

> 状态：**草案 v0.1（2026-12-14）**，待确认项见 §八；确认后冻结为 v1.0 再写实现。
> 范围：M5（[dev-plan.md](dev-plan.md)）｜ 相关：`axk_slot_io_t`（`axk_slot.h`）、`axk_common` CRC
> 一句话：**内核只管"存什么、怎么校验、写坏怎么办"；Flash 的读/写/擦由消费仓实现，经一个操作接口注入。**

---

## 一、职责边界

| 归本仓（内核） | 归消费仓（产品仓 / 板级） |
|---|---|
| 持久化镜像格式（头、CRC、序号、版本） | **`axk_store_io_t` 三个回调的实现**：把 read/write/erase 映射到 SDK Flash 驱动、片上/外部 Flash、文件或 RAM |
| A/B 两份交替写入、写序、掉电半写判定 | 在分区表/地址空间里划出状态区与参数区（各 2 个擦除扇区） |
| 启动扫描、选最新有效份、坏份回退 | 扇区字节数、区域基址（放进 `ctx` 或分区表） |
| 默认值、键表、值校验、版本迁移 | 参数键表的定义（键 id、默认值、值长度） |
| 状态机迁移表、非法迁移拒绝、恢复点 | 何时保存恢复点、开机是否恢复 RUN（策略） |
| 全部纯逻辑测试（RAM/故障注入桩） | 真实 NOR 的擦写特性、去抖、磨损均衡（属驱动/产品层） |

**内核不碰 Flash 驱动、不做 OTA、不做磨损均衡**（OTA 整体归产品仓，2026-12-14 已定）。

---

## 二、操作接口（消费仓实现）

头文件落点：`include/axk/common/axk_store.h`（草案）。语义与 `axk_slot_io_t` 同形，消费仓一套
函数可同时适配两者（是否合并见 §八-1）。

```c
/**
 * @brief 持久化存储操作接口：Flash 读/写/擦由消费仓实现，内核只调用它
 */
typedef struct axk_store_io {
    /** @brief 从 off 读 len 字节到 buf；成功 AXK_OK，失败 AXK_ERROR（不得部分成功却报 OK） */
    int32_t (*read)(void *ctx, uint32_t off, void *buf, uint32_t len);
    /** @brief 把 buf 写到已擦除区域 off..off+len-1；成功 AXK_OK，失败 AXK_ERROR（允许只写了一半） */
    int32_t (*write)(void *ctx, uint32_t off, const void *buf, uint32_t len);
    /** @brief 擦除 [off, off+len)；off 与 len 按消费仓擦除粒度对齐；成功 AXK_OK，失败 AXK_ERROR */
    int32_t (*erase)(void *ctx, uint32_t off, uint32_t len);
    void    *ctx;   /**< 回调上下文：区域基址、设备句柄等由消费仓自己放 */
} axk_store_io_t;
```

**对消费仓实现的硬要求**（内核按这些前提处理）：

| # | 要求 | 说明 |
|---|---|---|
| S1 | 同步完成、任务上下文调用 | 内核不加锁；禁止在中断里调用本模块 |
| S2 | `off` 相对"本镜像区域起点" | 状态区与参数区各自一个区域，由消费仓在 `ctx` 里区分基址 |
| S3 | `write` 只写已擦除区域，不跨扇区 | 内核保证发起时目标扇区已擦除；`write` 实现可按编程粒度分批，失败须返回 `AXK_ERROR` |
| S4 | `erase(off, len)` 对齐消费仓擦除粒度 | 内核按 `cfg.sector_bytes` 整扇区擦除；`sector_bytes` 必须是消费仓擦除粒度的整数倍 |
| S5 | 读失败/越界必须返回错误 | 不允许返回垃圾数据当成功（内核仍会校验 CRC，但不替驱动兜底） |
| S6 | 写失败时介质内容不确定 | 内核的写序 + CRC 已能识别并回退旧份；消费仓**不需要**实现事务 |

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

头部 24 字节一次性作为"提交记录"写（`hdr_crc` 覆盖 0..19）；`payload_len` 必须 ≤ `sector_bytes - 24`，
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

**值模型**：键 id 稳定（`uint16_t`，写入镜像**永不复用**，删键不回收）；值为定长槽位：

| 项 | 草案值 | 说明 |
|---|---|---|
| 最大键数 `AXK_PARAM_MAX_KEYS` | 16 | 超过则 `init` 失败（编译期表，不动态分配） |
| 单值最大 `AXK_PARAM_VAL_MAX` | 32 字节 | 数值/枚举用小端整数；字符串/二进制直接字节；**内核不解释语义** |
| 镜像最大载荷 | `AXK_PARAM_MAX_KEYS × (4 + AXK_PARAM_VAL_MAX)` = 576 字节（16 键时） | 必须 ≤ `sector_bytes - 24` |
| 载荷布局 | 按键表顺序的定长条目：`key(u16 LE) + len(u8) + reserved(u8) + value[AXK_PARAM_VAL_MAX]`（不足补 0） | 按 key 识别条目，键表顺序变化/删键也能迁移 |

**键表**由消费仓在 `init` 时传入（默认值 + 长度上限）：

```c
typedef struct axk_param_key {
    uint16_t key;        /**< 稳定键 id */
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
   io 只做读写擦；ctx 为消费仓区域基址。 */
int32_t axk_param_init(axk_param_t *p, const axk_store_io_t *io, const axk_param_cfg_t *cfg);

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
- 载荷里含 `schema_ver`：升级键表版本时旧版本镜像读出来要能迁移/回退（迁移函数由消费仓提供，
内核只保证"版本号不同 → 调迁移或回退默认"的机制，见 §八-2）。

---

## 五、`service/state` 契约（状态机 + 恢复点）

**状态**：`IDLE(0) / RUN(1) / FAULT(2) / UPGRADE(3)`（`UPGRADE` 只是"升级中"的占位状态，内核不执行 OTA）。

**迁移合法性表**（非法迁移返回 `AXK_ERROR` 且不改状态）：

| 从 \ 到 | IDLE | RUN | FAULT | UPGRADE |
|---|---|---|---|---|
| IDLE | — | ✓ | ✓ | ✓ |
| RUN | ✓ | — | ✓ | ✓ |
| FAULT | ✓ | — | — | ✓ |
| UPGRADE | ✓ | ✓ | ✓ | — |

**API 草案**：

```c
typedef struct axk_state_snap {
    uint8_t  phase;      /**< 当前状态（axk_state_phase_t） */
    uint8_t  last_diag;  /**< 最近一次故障诊断码（axk_diag_t） */
    uint16_t reserved;
    uint32_t boot_ok;    /**< 连续正常启动/心跳计数（由消费仓更新） */
} axk_state_snap_t;

typedef struct axk_state_cfg {
    uint32_t sector_bytes;   /**< 每个扇区字节数（≥ 24 + sizeof(axk_state_snap_t)） */
} axk_state_cfg_t;

int32_t axk_state_init(axk_state_t *st, const axk_store_io_t *io, const axk_state_cfg_t *cfg); /* 读恢复点 */
int32_t axk_state_get(const axk_state_t *st, axk_state_snap_t *out);   /* 只读快照 */
int32_t axk_state_transition(axk_state_t *st, uint8_t to, uint8_t diag); /* 按迁移表；非法拒绝 */
int32_t axk_state_commit(axk_state_t *st);   /* 把恢复点落盘（A/B 交替，同 §三） */
```

状态镜像的载荷 = `axk_state_snap_t`（8 字节，小端按字段顺序）；`schema_ver` 用于将来加字段。

**掉电恢复语义**：`init` 读到合法恢复点 → 加载 `phase/last_diag/boot_ok`；否则 `IDLE/NONE/0`。
**开机是否自动进 RUN 由产品决定**（内核只把恢复点交出来；建议默认 `IDLE`，由产品显式迁移到 `RUN`，
避免掉电后未经自检直接执行控制程序）。状态落盘时机由产品决定（例如进入 FAULT 或 RUN 稳定后 commit）。

---

## 六、掉电/故障的判据（无硬件可全测）

| # | 注入点 | 期望 |
|---|---|---|
| P1 | 空介质（全 0xFF） | `init` 成功，参数为默认值、状态为 IDLE；`source=DEFAULT` |
| P2 | 正常 `commit` 后断电重启 | 读回新值（参数/恢复点一致），`source` 指向新份 |
| P3 | 写 payload 一半掉电（`write` 只完成部分然后返回错误） | 重启仍是**旧值**（旧份有效）；不允许出现"半个新值" |
| P4 | 头部只写了一半就掉电 | 该份头校验失败 → 忽略；旧份生效；不崩、不卡死 |
| P5 | 擦除后未写就直接掉电 | 该份全 0xFF → 忽略；旧份生效 |
| P6 | 任意一份翻 1 bit（CRC 不符） | 回退另一份（`degraded=1`）；下次 `commit` 自然重建坏份 |
| P7 | 两份都坏 | 默认值/IDLE，不返回未初始化；`degraded=1` |
| P8 | `write`/`erase`/`read` 返回 `AXK_ERROR` | `commit` 返回错误，旧值仍可读；重试成功后可继续 |
| P9 | 序号回绕（`seq` 跨 2^32） | 仍能选出"较新"的一份（按无符号差值比较或显式回绕规则，冻结时定） |
| P10 | 全部掉电点扫描 | 对 `commit` 过程的每一次 `write`/`erase` 前后各注入一次"断电"（用桩记录操作序列逐点重放），P3–P5 不变式都成立 |

**测试用桩**（内核仓提供 `tests/test_state_param.c` + `tests/test_store.c`）：
- `axk_store_io_t` 的 RAM 后端：模拟擦除粒度扇区，`erase` 填 0xFF，`write` 只能写已擦除单元
  （写前未擦 / 写已写过单元 → 直接返回 `AXK_ERROR`，把写序错误当场抓住）；
- 断电注入：桩在每个 `write`/`erase` 后返回错误并停止，重启时用同一块 RAM 再 `init`；
- 覆盖率门槛：新增行 ≥95%；`commit`/`init` 全分支（含 io 失败）走完。

---

## 七、消费仓要做的接线（最小）

```c
/* 消费仓（产品仓）实现：把 axk_store_io_t 映射到自己的 Flash 驱动/分区 */
static int32_t board_store_read(void *ctx, uint32_t off, void *buf, uint32_t len)  { /* flash read */ }
static int32_t board_store_write(void *ctx, uint32_t off, const void *buf, uint32_t len) { /* flash write */ }
static int32_t board_store_erase(void *ctx, uint32_t off, uint32_t len) { /* flash erase */ }

static const axk_store_io_t s_param_io = { board_store_read, board_store_write, board_store_erase, &s_param_region };
static const axk_store_io_t s_state_io = { board_store_read, board_store_write, board_store_erase, &s_state_region };
```

分区表各留 2 个擦除扇区（A/B）；`axk_param_init(&p, &s_param_io, &cfg)`、`axk_state_init(&st, &s_state_io, &cfg)`。
消费仓不需要实现校验、写序、回退、版本迁移——那些在内核。

---

## 八、待确认项（确认后冻结为 v1.0）

1. **接口形态**：新开 `axk_store_io_t`（草案，位于 `common/`，state 与 param 共用），还是直接复用
   `axk_slot_io_t`？建议新开公共接口；slot 暂不动（两者签名一致，消费仓一套函数可填两处）。
2. **值模型与版本迁移**：`AXK_PARAM_VAL_MAX=32`、`AXK_PARAM_MAX_KEYS=16` 是否够用？
   迁移函数签名（旧 `schema_ver` + 旧载荷 → 新载荷）由内核调用还是消费仓在 `init` 后自行迁移？
   建议：内核提供 `axk_param_migrate_fn` 回调（消费仓实现迁移逻辑），内核负责检测版本差异并调用。
3. **state 是否持久化**：草案把"恢复点"做成可持久化（`axk_state_commit`），但**开机默认 IDLE、
   由产品决定是否恢复 RUN**。确认这个策略。
4. **UPGRADE 状态**：保留为占位（内核不做 OTA），还是删掉只留三态？
5. **并发与调用上下文**：三个 io 回调与 state/param API 只在任务上下文调用、不加锁（单生产者）——确认。
6. **区域划分**：state 与 param 各占 2 个擦除扇区（共 4 个）；`sector_bytes` 由消费仓在 `cfg` 传入
   （必须 ≥ 头部 + 载荷上限）。确认消费仓分区表里有对应空间。

---

## 九、不在本契约内

- Flash 驱动 / 分区表 / 磨损均衡 / 写保护（产品仓）；
- OTA 与固件升级流程（产品仓；`UPGRADE` 只是状态位）；
- 损坏事件的告警与上报通道（产品仓经日志/上位机处理）；
- 跨掉电的一致性与逻辑执行绑定的细节（M5b/M6；`exec-pluginless-test-plan.md` 的无插件测试集不含本项）。
