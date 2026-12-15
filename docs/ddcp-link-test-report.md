# DDCP（v1.5.2）链路测试报告：Power 板 ↔ Core 板

> 日期：2026-12-15
> 协议：DDCP **v1.5.2**（Power 仓 `third_party/ddcp` submodule `a03a856`，VERSION 文件仍标 1.5.1，v1.5.1→v1.5.2 仅 docs；AiPi-OS 制品 `aipi-os-beta-v0.0.28` ddcp_tag=v1.5.2）
> 角色：Power 板 CH32V203G6U6 = MCP server（插件端，固件 v0.2.1）；Core 板 BL618DG = MCP client（`app/ddcp`，经 UART2 115200 8N1）
> 结论：**主机侧 18 项 DDCP 应答断言 + 19 项 Power 算法断言全过；Core↔Power 上板联调通过（8 能力握手 + 能力调用 + 错误拒绝）**

---

## 一、主机侧（无需板子）

### 1.1 Power 仓 DDCP 应答形状自检（v1.5.2）

命令：`bash tools/ddcp_selftest/run.sh`（Power 仓）

```
== mask=64 -> -32002
  >> {"jsonrpc":"2.0","id":6,"method":"tools/call","params":{"name":"1.8","arguments":{"value":64}}}
  << {"jsonrpc":"2.0","id":6,"error":{"code":-32002,"message":"rejected"}}   [69 B]
== other plugin id 2.1 -> silent
== missing arguments -> -32602  [85 B]
== arguments as number -> -32602  [76 B]
== syntax error -> -32700  [73 B]
== unknown method -> -32601  [77 B]
== bad json -> -32700  [72 B]
stats: requests=9 errors=3 initialized=1 fails=0
ddcp_selftest: ALL PASS
```

覆盖：`initialize`/`notifications/initialized`/`tools/list`（8 条、≤512 B）/`tools/call 1.1`/`ping`；未知工具 `-32601`、越界 `-32002`、缺参/类型错 `-32602`、多插件静默、未知方法、坏 JSON。

### 1.2 Power 算法主机测试

命令：`bash tools/host_tests/run.sh`

```
power_math_test: all 19 checks passed
```

---

## 二、上板联调（Core BL618DG ↔ Power 板）

环境：Core 固件为产品仓 `b480d77`（`libs/aipi-os` v0.0.28，ddcp v1.5.2），Power 固件 v0.2.1；CH340 串口（WSL `/dev/ttyUSB0` 1.5 M）发 `pwr` 测试命令。

| 测试 | 命令 | 实测输出 | 结论 |
|---|---|---|---|
| 启动握手 | boot 日志 | `[ddcp] plugin channel open (uart2 @115200)`；`[ddcp] ready: 8 caps`（cap 1.1–1.8） | ✅ |
| 能力表/演示调用 | `pwr` | 列出 8 条能力 1.1–1.8；`[ddcp] demo call 1.1 -> 1` | ✅ |
| 读命令态掩码 | `pwr mask` | `pwr mask(cmd) = 0x01`（demo 打开 ch1） | ✅ |
| 读只读索引 9 | `pwr raw 1 7 9` | `ret=0 out=1`（与 mask 一致） | ✅ |
| 读 CH1 电流 | `pwr read 1` | `pwr read ch1 = 0 mA`（空载；有效应答） | ✅ |
| 未知工具 | `pwr raw 1 99 0` | `ret=-1 out=0`（拒绝） | ✅ |
| 越界参数 | `pwr raw 1 8 64` | `ret=-1 out=0`（mask 仅 0–63，拒绝） | ✅ |

（`pwr raw` 返回 `ret=-1` 表示 MCP 工具调用返回 JSON-RPC error；客户端已计超时/错误并重试。）

---

## 三、备注与限制

- 本轮只做协议/联调级验证（握手、能力表、只读/写能力、错误拒绝）；Power 板 v0.2.1 的电流精度与 3 s 滑动平均另见 Power 仓 `docs/firmware.md` 实测记录。
- DDCP v1.5.2 相对 v1.5.1 仅新增 docs/reviews（无 C 代码/头文件差异）；Core 侧头文件来自 `aipi-os-beta-v0.0.28`，Power 侧来自其 submodule `a03a856`。
- 未覆盖：多插件（v1.4.0 规则只留单插件）、并发/洪泛测试、掉线重握手（仅 boot 日志出现 `ready=0 → ready=1` 的初始化阶段）。

---

## 四、复现

```bash
# 主机侧（Power 仓）
cd /home/seahi/workspace/AiPi-MagicV1-Power
bash tools/ddcp_selftest/run.sh
bash tools/host_tests/run.sh

# 上板（Core 串口 shell，115200/1.5M 取决于 CH340 配置）
#   pwr                       # 握手/8 能力 + demo 调用
#   pwr mask                  # 0x01
#   pwr read 1                # CH1 mA
#   pwr raw 1 7 9             # 掩码索引
#   pwr raw 1 99 0            # 未知工具 -> 拒绝
#   pwr raw 1 8 64            # 越界 -> 拒绝
```
