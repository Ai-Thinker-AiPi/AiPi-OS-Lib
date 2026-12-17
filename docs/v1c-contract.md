# V1c 契约 v1.0（多插件枚举/在线 + 事件 ring + link 多实例）

> 状态：**v1.0 冻结（2026-12-15）**。范围据 [v1c-scope.md](v1c-scope.md) 的推荐案拍板：
> **V1c-MVP = A + C + D**；**不做**每插件在途队列（B）与签名/加密（E，推 V2）。
> 实现头文件：`include/axk/execution/axk_cap.h`（追加）、`include/axk/comm/axk_ddcp_transport.h`（追加）、
> 新头 `include/axk/comm/axk_ddcp_event.h`。ABI tag 升 **v1.2**。

---

## 零、边界与约束

- 不引入动态内存；不建任务、不碰 OSAL（内核只给 API 与静态数据结构）。
- 不改已有函数签名 / 已有结构体布局（只加函数、加一个新类型）；`AXK_ABI_TAG` 升 v1.2。
- **内存优先**：新增唯一会随使用增大的静态对象是事件 ring，默认 **144 字节**（32 条 × 4 B + 计数），
  容量可用编译宏覆盖；不新增全局表/缓冲；`axk_cap_reg` 不增字段（枚举/在线状态只用现有 `desc[]/cnt`）。

---

## 一、A · 多插件枚举与在线状态（`axk_cap.h`）

`axk_cap_reg_t` 原样不变（`desc[AXK_DESC_MAX]` + `cnt`）。新增**只读枚举**与**valid 置位**：

```c
uint32_t axk_cap_reg_count(const axk_cap_reg_t *reg);                 /* 条目数；非法/计数坏 → 0 */
const axk_cap_desc_t *axk_cap_reg_at(const axk_cap_reg_t *reg, uint32_t index);
const axk_cap_desc_t *axk_cap_reg_at_plugin(const axk_cap_reg_t *reg, uint8_t plugin_id, uint32_t index);
int32_t axk_cap_set_valid(axk_cap_reg_t *reg, uint8_t plugin_id, uint8_t cap_id, uint8_t valid);
int32_t axk_cap_set_plugin_valid(axk_cap_reg_t *reg, uint8_t plugin_id, uint8_t valid);
```

口径：
- 枚举按**登记顺序**（稳定）；`at_plugin(reg, pid, k)` 取该插件第 k 个条目（只数该插件）。
- 枚举/查找**不看 valid**（原 `lookup` 口径不变）；`axk_cap_invoke_id()` 对 `valid=0` 仍返回
  `AXK_ERROR` 且**不触达远程出口**（原实现已有，V1c 用例钉住）。
- `valid` 只允许 0/1；`set_valid` 未找到条目返回 `AXK_ERROR`；`set_plugin_valid` 该插件
  一条都没有也返回 `AXK_ERROR`（不静默成功）；`cnt > AXK_DESC_MAX` 的坏表一律拒绝/返回空/0。
- **谁判在线**：内核不建任务、不判超时；产品仓按自己的心跳节奏调 `set_valid` /
  `set_plugin_valid`（例如心跳超时该插件全 0，恢复后置 1）。内核只给 API。

`axk_ddcp_transport.h` 追加：

```c
int32_t axk_ddcp_transport_handshake_plugin(axk_ddcp_transport_t *tp, axk_cap_reg_t *reg,
                                            uint8_t plugin_id, uint32_t *count,
                                            uint32_t *dropped, uint32_t timeout_ms);
```

- 流程与原 `axk_ddcp_transport_handshake()` 相同（initialize → notification → tools/list）。
- 区别：**不清空注册表**（可对多个插件依次调用，原有条目保留），只登记 `tools[]` 里
  `plugin_id` 匹配的条目；不匹配的**跳过、不计入 dropped**。
- `count` = 本次成功登记条数；`dropped` = 解析丢弃 + （匹配条目）登记失败条数。
- 原 `axk_ddcp_transport_handshake()` 语义不变（清空重填、全量登记）。
- **限制（诚实写明）**：DDCP v1.5.2 的 `tools/list` 尚无 `params.plugin_id` 过滤，共总线多插件
  同时应答时设备只能取第一个应答。本入口是"对收到的 tools[] 按 plugin_id 过滤登记"；
  **DDCP 仓补上协议过滤（`tools/list params.plugin_id`）后语义不变，才真正按需询问单个插件**。
  该协议项在 DDCP 仓排期，不属本次实现范围（V1c 的"枚举"在协议层仍受此限）。

---

## 二、C · 事件上报 ring（新头 `include/axk/comm/axk_ddcp_event.h`）

```c
#ifndef AXK_DDCP_EVENT_RING_CAP
#define AXK_DDCP_EVENT_RING_CAP 32U      /* 可编译覆盖 1..65535；越小越省内存 */
#endif

typedef struct axk_ddcp_event { uint8_t plugin_id, cap_id; int16_t value; } axk_ddcp_event_t;  /* 4 B */

typedef struct axk_ddcp_event_ring {
    axk_ddcp_event_t items[AXK_DDCP_EVENT_RING_CAP];
    uint32_t pushed, dropped;
    uint16_t head, count;
    uint8_t  initialized;
} axk_ddcp_event_ring_t;                 /* 默认 32 条：144 B（静态/全局分配） */

typedef struct axk_ddcp_event_ring_stats {
    uint32_t count, capacity, pushed, dropped;
} axk_ddcp_event_ring_stats_t;

int32_t  axk_ddcp_event_ring_init(axk_ddcp_event_ring_t *ring);
int32_t  axk_ddcp_event_ring_push(axk_ddcp_event_ring_t *ring, uint8_t plugin_id, uint8_t cap_id, int16_t value);
int32_t  axk_ddcp_event_ring_pop(axk_ddcp_event_ring_t *ring, axk_ddcp_event_t *out);
uint32_t axk_ddcp_event_ring_drain(axk_ddcp_event_ring_t *ring, axk_ddcp_event_t *out, uint32_t max);
int32_t  axk_ddcp_event_ring_status(const axk_ddcp_event_ring_t *ring, axk_ddcp_event_ring_stats_t *out);
int32_t  axk_ddcp_event_ring_clear(axk_ddcp_event_ring_t *ring);
void     axk_ddcp_event_ring_on_event(void *ctx, uint8_t plugin_id, uint8_t cap_id, int16_t value);
```

语义：
- **FIFO（最旧在前）**；`push` 在满时**覆盖最旧那条**并 `dropped++`；`pushed` 记累计入队
  （含被挤掉的）；`count` ∈ 0..CAP。
- `pop`：有则 `AXK_OK` 填 `out`；空/参数非法 → `AXK_ERROR`。
- `drain`：最多取 `max` 条，返回实际条数（0 = 空或参数非法）；`max=0` 返回 0。
- `clear`：条目与 `pushed/dropped` 一起归零；`init`：全结构清零 + `initialized=1`。
- `status.capacity == AXK_DDCP_EVENT_RING_CAP`。
- **用法**：`axk_ddcp_transport_init(&tp, tx, ctx, axk_ddcp_event_ring_on_event, &ring)`；
  回调里 O(1) 写入、不阻塞；消费在任务里 `pop`/`drain`。**单生产者**：写入发生在 link 解析
  回调（可能是中断/另一任务）→ 如与消费并发，由产品仓串行化（本模块不加锁，与内核其它模块一致）。
- 与 `axk_event_t`（32 位任务位图）无关、不混用。`on_event` 适配器签名与 `axk_ddcp_event_fn` 一致
  （编译期由赋值检查）。
- 内存：`sizeof(axk_ddcp_event_t)=4`、`sizeof(axk_ddcp_event_ring_t)=144`（默认容量）、
  `sizeof(axk_ddcp_event_ring_stats_t)=16`（host 64 位实测）。**不想用 ring 的消费方无需定义该对象
  ——零常驻内存**（代码在静态库里，按需链接）。

---

## 三、D · `axk_link` 多实例（不新增 API）

- `axk_link_t` 全部状态在实例内、无静态可变全局 → **多个实例可并存**，各自 `init` 一份静态实例
  （每份 ≈3.2 KB）即可。V1c 增加用例 `case46`：两实例各带独立内存线路，交错发送/收包/复位，
  数据与统计互不串。`host-link.md` §七补说明。
- `axk_ddcp_cap_bridge` 的 `s_axk_cap_tp` 仍为**单绑定**（V1c 不扩多链路路由表）；文档写清。

---

## 四、ABI / 版本 / 兼容

- `AXK_ABI_TAG` **v1.2**：常数 `0x1A2B3C4E → 0x1A2B3C4F`，并纳入
  `axk_ddcp_event_t / axk_ddcp_event_ring_t / axk_ddcp_event_ring_stats_t` 的 sizeof。
  host 64 位钉住值 **`0x18514725`**（`tests/test_abi.c`；Linux/sim/E1/Windows 同值）。
- 旧 API/结构体布局不变；新函数为增量。消费侧需升制品头文件并**重新编译**（tag 变了）。
- 若改了 `AXK_DDCP_EVENT_RING_CAP`：ring sizeof 变 → 本地 tag 变、核心库 tag 是默认容量下算的 →
  **会不一致**。结论：容量覆盖只能"核心库与消费侧用同一 `-DAXK_DDCP_EVENT_RING_CAP` 一起重编"，
  或保持默认 32（推荐）。文档与头文件注释都写明。

---

## 五、验收（本版测试）

| 用例 | 覆盖 |
|---|---|
| `test_ddcp_event.c` | 参数/未初始化防御；FIFO 顺序与负值；**满丢最旧 + dropped/pushed 计数**；溢出后顺序；drain 部分/全部；clear 归零；`on_event` 适配器（含空 ctx）；与 `axk_ddcp_event_fn` 签名一致 |
| `test_cap.c` 第 18 组 | `reg_count` / `reg_at` / `reg_at_plugin` 顺序与越界/空表；`set_valid` / `set_plugin_valid`（0/1、非法值、不存在、空表）；valid=0 时 invoke 不触达远程；坏 `cnt` 拒绝 |
| `test_ddcp_transport.c` 第 39 组 | `handshake_plugin` 只登记匹配插件、**不清空既有条目**、无匹配 count=0、重复枚举计 dropped、空参数拒绝 |
| `test_link.c` case46 | 两实例交错收发互不串（数据/块数/统计/复位） |
| `test_abi.c` | tag v1.2 钉住值 + 三个新结构体 sizeof + 纳入公式 |

覆盖率门槛仍为 95%；`docs/tests.md` 的计数/覆盖表随本版更新。
