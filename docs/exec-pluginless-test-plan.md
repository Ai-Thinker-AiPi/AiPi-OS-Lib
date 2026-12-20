# 逻辑执行（无插件）测试方案

> 更新：2026-12-14 · 适用：内核 `beta-v0.0.23` 起（`tests/test_exec_pluginless.c` 随仓提供）
> 定位：**在没有外部插件（无 DDCP 对端、无插件总线、无板卡外设）的前提下**，把
> 「程序装载 → 字节码执行 → 能力调用 → 调度驱动」这条逻辑执行链路测透。
> 配套：`tests/test_exec_pluginless.c`（T1/T3/T4）、`tests/test_sim.c`（T2）、
> `tests/test_runfile.c`（T5）、`tests/test_sched.c` / `test_vm*.c` / `test_selftest.c`（底层单件）。

---

## 一、为什么能"无插件"测

执行层三处都是**注入式出口**，没有一处写死"插件"：

| 环节 | 接口 | 真实来源 | 无插件时换成 |
|---|---|---|---|
| VM 调能力 | `axk_vm_cap_fn`（`axk_vm_run/step` 的参数） | 运行时把能力层 / DDCP 接到这个函数指针 | 测试桩：按 `plugin_id/cap_id` 返回值并记录调用序列 |
| 能力层 | `axk_cap_invoke_id(reg, plugin, cap, in, out)` | COMPUTE 走本地绑定；其余走 `axk_cap_set_remote()` 注入的 DDCP 出口 | `axk_cap_bind_local()` 绑本地算法 + `axk_cap_set_remote(stub)` 模拟远程插件 |
| 周期驱动 | `axk_sched_tick(s, now_ms, cap_fn, ctx)` | 产品侧 T1 任务睡眠到 `axk_sched_next_deadline()` | 直接喂 `now_ms`（虚拟时钟），不建任务、不碰 OSAL |

另外 `axk_sim_load_text` / `axk_sim_run(opt, trace)` 本身就是不依赖硬件的"文本装载 + 轨迹回放"，
可以用它做手工对照。

**无插件 ≠ 不测能力**：能力语义（返回值、入参传递、失败诊断）都用桩覆盖；
"插件真的连上了没有"才属于 DDCP / 硬件项（`pending-hardware-tests.md` 的 H1–H7）。

---

## 二、测试层次与用例

### T1 文本程序 → VM + 能力桩（`exec_pluginless` case1/case2）

程序与 `demos/loop.axk` 相同（有人开灯、无人关灯）。期望：

| 场景 | 期望调用序列 | 期望结果 |
|---|---|---|
| `sensor=1` | `READ(1,1)→1`，`CALL(3,2,in=1)` | `AXK_OK`，`diag=NONE` |
| `sensor=0` | `READ(1,1)→0`，`CALL(3,3,in=0)` | `AXK_OK`，`diag=NONE` |
| `cap_fn == NULL` | — | `AXK_ERROR`，`diag=CAP_MISSING` |
| 栈溢出（18 条 `LOAD`） | — | `AXK_ERROR`，`diag=VM_FAULT` |

覆盖点：`READ/JZT/LOAD/CALL/JMP` 分支、感知值经栈传递、能力缺失与 VM 故障诊断可区分。

### T2 仿真库轨迹（`sim_run`，已存在）

`axk_sim_load_text` + `axk_sim_run`，用 `axk_sim_trace_fn` 断言事件序列与参数。
`tests/test_sim.c` 已覆盖有人/无人两种轨迹；`demos/light.axk`（`CALL(3,1,in=1)`、
`demos/fault.axk`（失败 + `VM_FAULT`）可用同一 API 直接跑，供上位机对照。

### T3 能力层（`exec_pluginless` case3，无插件直调 + VM 适配）

| 能力 | 注册/绑定 | 调用 | 期望 |
|---|---|---|---|
| 本地算法 `COMPUTE(0,1)` | `axk_cap_reg_add` + `axk_cap_bind_local(0,1,×2)` | `invoke_id(reg,0,1,21)` | `42`，**不走**远程桩 |
| 执行类 `ACTUATOR(3,2)` | `axk_cap_reg_add` + `axk_cap_set_remote(桩: in+5)` | `invoke_id(reg,3,2,10)` | `15`，远程桩被调 1 次 |
| 未登记 `(9,9)` | — | `invoke_id(reg,9,9,...)` | `AXK_ERROR` |
| VM 走适配器 | `cap_adapter` → `axk_cap_invoke_id` | 程序 `LOAD 21 / COMPUTE 0 / CALL 1` | 先本地翻倍得 42，远程桩收到 `in=42` |

覆盖点：COMPUTE 与远程能力分流、未登记/未绑定必须失败、`axk_cap_set_remote(NULL)` 复位。

### T4 调度驱动（`exec_pluginless` case4，T1 任务替身）

两个程序（`HALT` 正常 + 栈溢出故障），周期 100 ms，`now` 从 0 起：

| tick 时刻 | 期望 |
|---|---|
| 99 | 都不执行（首次到期 100） |
| 100 | 各执行 1 次；故障程序 `faults=1`、`last_diag=VM_FAULT`；正常程序不受影响 |
| 100（再 tick） | 不重跑（同一 tick 一个程序最多一次） |
| 350 | 落后超过一个周期：**只补跑一次**、`lates` 计 2（两个槽各 1 次）、下次截止重排为 `now+period=450` |

覆盖点：绝对时间节拍、不补跑、故障隔离、`next_deadline` 重排——全在虚拟时钟上，无需硬件。

### T5 运行文件路径（`runfile_decode`，已存在）

`test_runfile` 覆盖 AXK-RUN v2 解码（CRC32、改一字节必须拒、verifier 扩展点）。
解码产物 `axk_prog_t` 与 T1 的输入是同一个结构——**产品侧可把"解码 + `axk_vm_run`"连成一条
端到端用例**（本仓建议 M5 一并补；当前由 `prog_load` 文本路径与 `runfile_decode` 分头覆盖）。

### T6 真机无插件（产品仓执行，本仓给判据）

| 项 | 做法 | 判据 |
|---|---|---|
| 内核自检 | `axk_kernel_selftest(&diag)` | 返回 `AXK_OK`，`diag=NONE` |
| 本地 COMPUTE | `axk_cap_reg_add` + `axk_cap_bind_local` | 程序调用返回约定值 |
| 调度任务 | 产品 T1 任务按 `axk_sched_next_deadline` 睡眠、醒来 `axk_sched_tick` | 周期与不补跑符合 T4 判据 |
| 结果外带 | 通过 `axk_link`（见 [host-link.md](host-link.md)）或日志 | 上位机收全结算 `OK` |

---

## 三、判据清单（可执行）

- `./build-lin-t/tests/test_exec_pluginless` 打印 `[PASS]` 且返回 0；
- `ctest --test-dir build-lin-t -R 'exec_pluginless|vm_run|vm_step|vm_faults|cap_registry|sched|prog_load|runfile_decode|kernel_selftest'` 全绿；
- `ctest --test-dir build-sim-t -R 'sim_run'` 全绿；
- 三条诊断码必须分得清：`CAP_MISSING`（没给出口）≠ `CAP_FAIL`（出口返回错）≠ `VM_FAULT`（程序自身错）；
- 调度不补跑：`lates` 只在"落后超过一周期"时增长，且每槽每次 tick 最多执行一次。

---

## 四、怎么跑

```bash
# 主机（Linux/WSL）
cmake -S . -B build-lin-t && cmake --build build-lin-t -j8
./build-lin-t/tests/test_exec_pluginless
ctest --test-dir build-lin-t -R 'exec_pluginless|vm|cap|sched|prog|runfile|selftest'

# 仿真构建（含 sim_run）
cmake -S . -B build-sim-t && cmake --build build-sim-t -j8
ctest --test-dir build-sim-t -R 'sim_run|exec_pluginless'
```

---

## 五、这张方案**不**证明什么（避免误判）

1. **真实插件/DDCP 链路**：插件有没有应答、超时重发、掉线——是 DDCP 硬件项 H1–H7；
2. **时序与并发**：抢占、中断、真实时钟抖动——由 E1 与真机项覆盖，虚拟时钟不证明这些；
3. **掉电保存**：state/param 的 Flash 持久化不在本方案内（属开发计划 M5，判据见
   [dev-plan.md](dev-plan.md) M5：掉电重启保持、半写/坏 CRC 回退默认、版本迁移）；
4. **传输层**：`axk_link` 的线格式与结算由 `test_link` 与 HL1–HL8 覆盖。

---

## 六、与"下一步"的关系

- **掉电保存（M5：`service/state` + `service/param`）+ 逻辑执行装配** 是 host link 之后
  内核侧剩下的两块 P0——前者让程序与参数在重启后还在，后者让"程序真的按周期跑起来"
  有明确装配契约：产品 T1 任务 → `axk_sched_tick` → `cap_adapter` → `axk_cap_invoke_id`，
  程序来自 `axk_prog_load` 文本或 `axk_runfile_decode_ex` 运行文件。
- 本方案保证**在拿到插件硬件之前**，这条链的逻辑正确性已经被钉住；插件接上后只需再验
  `axk_cap_set_remote` 指向真实 DDCP 出口的那一段（H1–H7）。
