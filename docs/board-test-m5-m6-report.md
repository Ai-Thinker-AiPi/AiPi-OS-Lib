# M5/M6 上板测试报告（AiPi-MagicV1 / BL618DG）

> 日期：2026-12-15
> 执行方：产品仓 `AiPi-MagicV1-RTOS`（烧录、串口、上板归产品仓）
> 制品：`aipi-os-beta-v0.0.28`（tag commit `71f2da9` / kernel `25f1193` / DDCP `v1.5.2` / SDK `v2.3.40`）
> 判据：`docs/board-test-m5-m6.md`、`docs/state-param-contract.md` v1.0、`docs/console-logdump-contract.md` v1.0
> 产品仓提交：`d0a0bee`（接入）、`b480d77`（评审整改）
> 结论：**A1–F2 共 23 条用例全部 PASS**（设备 `m6 selftest` 21 项断言 pass=21 fail=0）

---

## 一、环境与产品侧接入

### 1.1 硬件/通道

- AiPi-MagicV1（BL618DG）；板载 USB-C → USB-CDC（Windows COM9，`ffff:0002`）
- 调试串口 CH340 → WSL `/dev/ttyUSB0`（1.5 M，Seahi Serial MCP WSL 分栏读写）

### 1.2 产品侧胶水（`app/service/axk_app_service.c`）

| 项 | 值/说明 |
|---|---|
| Flash 区间 | OTA 元信息 0x600000（4 KB，既有）；**state 0x601000**、**param 0x603000**（各 2×4 KB 扇区）；slot 0x605000（2×8 KB，仅用于 console `slot` 命令） |
| 存储回调 | 经 `g_axk_port->flash_read/write/erase`，`axk_slot_io_t.ctx` 存区域基址，`off` 相对区域起点 |
| param | 键表 k1=2 字节、k2=4 字节；`sector_bytes=4096`、`schema_ver=1`、`migrate=NULL` |
| state | `axk_state_t`，`sector_bytes=4096` |
| slot | `axk_slot_t`，初始化为空（`active=none`，两槽 EMPTY） |
| console | 后端绑定 state/param/slot/diag/link/now_ms；扩展命令 4 个：`logdump`、`setp`、`commitp`、`setstate` |
| M6 自测 | shell `m6 selftest`：D2–D5 + E1–E5 共 21 项断言（输出 `[m6] <name> PASS/FAIL`） |
| 测试 shell | `m5 status｜set｜commit｜state｜bootok｜scommit｜flip｜wipe`；`m6 run｜log｜status｜con on|off｜selftest` |
| link 回环 | `m6 con on` 后，上位机经 `axk_link` 发命令行载荷 → console feed → 响应经 `axk_link_begin/send/end` 帧化回传 |

- `m5 status` 额外打印 `flash writes=<n> erases=<n>`（存储回调真实计数），用于 A4/B3 的 no-op 断言。
- 槽位/行宽/命令参数等均按产品侧测试需要提供；console 内建命令仍只读（改值只经扩展命令或 shell）。

---

## 二、用例结果（A1–F2，23 条）

| # | 期望摘要 | 实测 | 通过 |
|---|---|---|---|
| A1 | 未 commit 不持久化 | RAM 改后 `key1=AABB`；RTS 重启后回 `0000`，param source=0 seq=0 | ✅ |
| A2 | 首次 commit → `source=1 seq=1` 重启保持 | commit 后与重启后均 source=1 seq=1 degraded=0，key1=AABB | ✅ |
| A3 | 第二次 commit → `source=2 seq=2` | 重启后 source=2 seq=2，key1=AABB key2=10203040 | ✅ |
| A4 | 同值 set/commit 不写盘 | source=2 seq=2 不变；**flash writes/erases 增量 0** | ✅ |
| B1 | RUN+boot_ok=7+commit，重启仍 run | `state phase=run last_diag=0 boot_ok=7 source=1 seq=1 degraded=0`（重启后同） | ✅ |
| B2 | FAULT→重启保留 phase/diag/boot_ok | 重启后 `state phase=fault last_diag=4 boot_ok=8 source=2 seq=2 degraded=0` | ✅ |
| B3 | 非法迁移被拒且不改状态 | IDLE→IDLE FAIL；FAULT→RUN FAIL；随后 `m5 scommit` 返回 OK、source/seq 不变、**flash 计数增量 0** | ✅ |
| B4 | 未 commit 迁移重启丢失 | RAM 变 idle；重启回上次 commit 的 fault（source=2 seq=2） | ✅ |
| C1 | 单份坏 → 回退 + degraded=1；commit 修复 | flip 活跃 B 后：param source=1 seq=1 degraded=1、k1=AABB/k2=0；state phase=run boot_ok=7 source=1 seq=1 degraded=1；随后 param 改值 commit 与 state bootok=9 commit 后两区均 degraded=0（param source=2 seq=2；state seq=2） | ✅ |
| C2 | 两份坏 → 默认值/IDLE + degraded=1 | param source=0 seq=0 degraded=1 默认值；state phase=idle boot_ok=0 source=0 seq=0 degraded=1 | ✅ |
| C3 | 空 Flash 首启为默认值 / IDLE / degraded=0 | `m5 wipe` 擦空后 RTS 冷启动：param source=0 seq=0 degraded=0（0000/00000000）；state phase=idle boot_ok=0 source=0 seq=0 degraded=0 | ✅ |
| D1 | 6 条内建命令输出逐字一致 | 经 `m6 run <cmd>` 捕获输出 HEX 逐项校验（格式见下节） | ✅ |
| D2 | 参数错误/未知命令/超长行/恢复 | selftest：unexpected-arg / unknown-cmd / line-too-long / recover 全 PASS | ✅ |
| D3 | 未接线 → `not attached` | selftest：state/param/slot/diag/link 五条 not attached 全 PASS | ✅ |
| D4 | 分片/NUL/空行/无换行不执行 | selftest：split-feed / nul-ignored / empty-line / no-newline-no-exec PASS | ✅ |
| D5 | 扩展命令注册/重名/覆盖内建/表满/help 列出 | selftest：register-rules / help-custom PASS | ✅ |
| E1 | 快照顺序与换行 | `line1\nline2\nline3\n`，records=3 truncated=0 | ✅ |
| E2 | 超长行截断 + truncated_lines | truncated_lines=1、text_bytes_total +128、行恰 128 字节 | ✅ |
| E3 | 溢出挤最旧行 + dropped_lines | 9×126B 行：records=8 bytes=1024 dropped_lines=1，快照为最新 8 行 | ✅ |
| E4 | 快照只拷完整行 + truncated 标志 + 无副作用 | cap 8/7 → 6B+truncated=1；cap 2 → 0B+truncated=1；cap0/NULL → 0B；两次快照一致 | ✅ |
| E5 | clear 归零 | 全部计数 0、快照空、truncated=0 | ✅ |
| F1 | link 下发 state → 响应一致、结算 OK | 响应 64B `state phase=run last_diag=0 boot_ok=7 source=1 seq=1 degraded=0`；帧校验 id=0x6000 total_len=64 total_blocks=1 data_blocks=1 seq_ok=True eot=1 errors=[]；设备 `link stats` xfer_ok=2 rx_crc_err=0 tx_err=0 | ✅ |
| F2 | link 下发 logdump → 快照响应、结算 OK | 响应 18B `line one\nline two\n`；帧校验 id=0x6000 total_len=18 total_blocks=1 data_blocks=1 seq_ok=True eot=1 errors=[]；设备 `link stats` tx_bytes=82/2 次、tx_err=0 | ✅ |

---

## 三、关键输出（实测）

### 3.1 D1 内建命令（`m6 run <cmd>` 的 HEX 回读）

```
help : built-in: help state param slot diag link
       custom: logdump setp commitp setstate
state: state phase=idle last_diag=0 boot_ok=0 source=0 seq=0 degraded=1
param: param source=0 seq=0 degraded=1
       key=1 len=2 value=0000
       key=2 len=4 value=00000000
slot : slot active=none
       slot idx=0 state=0 seq=0 tries=0
       slot idx=1 state=0 seq=0 tries=0
diag : diag uptime_ms=9745 heartbeats=9 misses=1 check_runs=9 check_fails=0 faults=0 last_fault=0 healthy=0
link : link rx_bytes=0 rx_blocks=0 rx_eot=0 rx_crc_err=0 rx_blk_err=0 rx_desync_bytes=0 rx_short_events=0
       link tx_blocks=0 tx_bytes=0 tx_partial=0 tx_err=0 tx_xfers=0 rx_xfers_ok=0 rx_xfers_bad=0 rx_xfer_gaps=0
```

（该次 D1 执行时设备刚完成 C2 双份损坏回退，故 state/param 显示 source=0 degraded=1；格式逐字符合契约。）

### 3.2 M6 自测（`m6 selftest`）

```
[m6] D2-unexpected-arg PASS / D2-unknown-cmd PASS / D2-line-too-long PASS / D2-recover PASS
[m6] D3-state/param/slot/diag/link-not-attached ×5 PASS
[m6] D4-split-feed / nul-ignored / empty-line / no-newline-no-exec PASS
[m6] D5-register-rules / D5-help-custom PASS
[m6] E1-snapshot-order PASS / E2-truncated-128 PASS / E2-line-exact-128 PASS
[m6] E3-overflow-oldest PASS / E4-partial-snapshot PASS / E5-clear PASS
[m6] selftest pass=21 fail=0
```

### 3.3 F1/F2（PC `tools/link_tool.py console --port COM9 --text ...`）

```
F1: sent=6B frames=3 errors=[] resp_len=64 id=0x6000 total_len=64 total_blocks=1 data_blocks=1 seq_ok=True eot=1 PASS
F2: sent=8B frames=3 errors=[] resp_len=18 id=0x6000 total_len=18 total_blocks=1 data_blocks=1 seq_ok=True eot=1 PASS
设备 link stats: rx_bytes=538 rx_blocks=4 rx_eot=2 rx_crc_err=0 rx_blk_err=0 desync=0 short=0
               tx_blocks=4 tx_bytes=82 tx_partial=0 tx_err=0 xfer_ok=2 xfer_bad=0 gaps=0
```

### 3.4 `m5 status` 示例（含写计数）

```
param source=2 seq=2 degraded=0
key=1 len=2 value=AABB
key=2 len=4 value=10203040
state phase=fault last_diag=4 boot_ok=8 source=2 seq=2 degraded=0
flash writes=12 erases=4
```

---

## 四、发现与反馈（给内核侧参考）

1. **`axk_link` 不把元数据块交付 `on_block`**（v0.0.28 实测）：产品侧最初按“元数据块到达时清空 console 载荷缓冲”实现，结果跨传输累计；改为在**新传输首个数据块回调**（`xfer_active` 从 0→1）清空后正常。建议在 `axk_link.h` 明确 `on_block` 是否交付元数据块，或在文档标注。
2. 其余行为与 `state-param-contract.md` v1.0、`console-logdump-contract.md` v1.0、`board-test-m5-m6.md` 一致，无偏差。
3. 产品侧补充了 `flash writes/erases` 计数（仅测试观测用），建议内核/测试说明可保留类似观测点用于 no-op 判定。

---

## 五、已知限制

- “断电重启”用 CH340 的 RTS 硬件复位实现（芯片从 Flash 重新启动）：只证明**重启后从 Flash 重载**，不等价于真实拔电；未覆盖断电保持时间、擦/写过程中掉电/欠压。
- slot 区仅用于 D1 的 `slot` 命令（EMPTY），未做程序槽写入/切换测试（不在 M5/M6 判据内）。
- console 扩展命令表上限 4 个（内核契约），产品当前已注册满（logdump/setp/commitp/setstate）；`commitst` 经 shell `m5 scommit` 触发。
- 测试在 Windows(COM9 CDC) + WSL(`/dev/ttyUSB0` CH340) 环境完成。

---

## 六、复现

```bash
# 产品仓（WSL）
cd /home/seahi/workspace/AiPi-MagicV1-RTOS
make && make ota                       # 已固定 libs/aipi-os = aipi-os-beta-v0.0.28
python3 tools/board_m5m6_test.py       # A/B/C/D/E 自动跑（RTS 复位），期望 SUMMARY pass=25 fail=0

# 准备 F 用例设备状态（shell over /dev/ttyUSB0）
#   m5 wipe ; m5 state run ; m5 bootok 7 ; m5 scommit ;
#   m6 log line one ; m6 log line two ; link backend host ; m6 con on
# PC（Windows）
python link_tool.py console --port COM9 --text "state"
python link_tool.py console --port COM9 --text "logdump"
```

**配套**：产品仓 `app/service/axk_app_service.c`、`tools/board_m5m6_test.py`、`tools/link_tool.py`、`docs/m5-m6-board-test.md`。
