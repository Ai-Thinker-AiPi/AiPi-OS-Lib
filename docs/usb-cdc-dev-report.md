# USB-CDC → AiPi-OS 上位机链路开发与测试报告

> 日期：2026-12-14
> 测试对象：AiPi-MagicV1（BL618DG）板载 USB2.0 USB-C，产品仓 `AiPi-MagicV1-RTOS` 的 `board/aipi-os` USB-CDC 实现
> AiPi-OS 制品：`aipi-os-beta-v0.0.22`（tag commit `52f489a` / kernel `9b43dff` / **ddcp_tag `v1.5.2`**，SDK `v2.3.40`）
> 产品仓提交：`f761b4d`（link 功能 M0–M5 完成，并已对齐 v0.0.22）

---

## 一、结论摘要

USB-CDC 已经把 PC 侧字节流完整、可背压地送进 AiPi-OS 的 `axk_link`（`AXK_CHAN_HOST` 平台通道），
上行/下行、断连重连、故障注入与 1 小时长稳都已实测通过：

| 项 | 结果 |
|---|---|
| 枚举 | Windows 识别 `ffff:0002`「USB 串行设备 (COM9)」，产品串 `AiPi-MagicV1 HOST` |
| 设备控制台（CH340 1.5 M，WSL `/dev/ttyUSB0`，Seahi Serial MCP WSL 分栏） | `usbcdc ready=1`；测试全程 `rx=660924 tx=207139 drop=0` |
| 协议自测（板内回环，非 CDC） | T2–T6/M1 ALL PASS（M1 1024 KB 1.34 s ≈1.34 MB/s） |
| PC 向量 A/B/C（经 CDC） | 结算 `ok=1`，CRC32 = 3610a686 / 00000000 / ed086180 |
| 200 KB 随机文件 | 20/20 + 本次 3/3 PASS，CRC 与 PC 一致，单次约 1.3–3.3 s（≤5 s） |
| 故障注入 | 8/8 PASS：GAP / LEN_MISMATCH / BLK_MISMATCH / 半帧 / 重同步 / 超时恢复 |
| T15 设备→主机背压 | 主机停读 1.5 s：Δtx_partial=1、Δtx_bytes=199584、payload 全对 |
| T14 中途复位重连 | 复位后重枚举，再传 cross 向量 reason=0、无串包 |
| T17 1 h 长稳 | 390/390 PASS，60.1 min，平均 1297 KB/min |
| 10 min 空闲 | 空闲后 hello 向量 PASS |

结论：`axk_link` 在 USB-CDC 上无需任何接口改动即可工作；平台侧只需实现
`axk_port.chan_open/send/recv`（`AXK_CHAN_HOST`），其余收发、块校验、整包 CRC32 都由 AiPi-OS 制品完成。

---

## 二、硬件与软件栈

### 2.1 硬件

- SoC：BL618DG，USB2.0 High-Speed Device
- 引脚：D+ = IO40，D- = IO41（板载 USB-C，见 `board/magicv1/board_gpio.c: board_usb_gpio_init`）
- 调试串口：CH340（独立 USB 口）→ WSL `/dev/ttyUSB0`，1.5 M Baud，Seahi Serial MCP WSL 分栏监控
- 上位机通道：板载 USB-C 的 CDC ACM（Windows 端 COM9）

### 2.2 设备端（产品仓 `board/aipi-os`）

| 文件 | 职责 |
|---|---|
| `aipi_os_usb_cdc.c/.h` | CherryUSB Device + CDC ACM：描述符（VID 0xFFFF / PID 0x0002，Product 串）、端点（OUT 0x04 / IN 0x83 / INT 0x85）、收/发环、事件处理、背压 |
| `usb_config.h` | CherryUSB 裁剪：`CONFIG_USB_HS`（BL618DG）、关闭 USB 诊断打印 |
| `aipi_os_port.c` | `AXK_CHAN_HOST` 的 `chan_open/send/recv` 直接接 CDC（`app/` 不碰 `bflb_*`/USB SDK） |

关键参数（`aipi_os_usb_cdc.c`）：

| 参数 | 值 | 说明 |
|---|---|---|
| `AXK_CDC_MPS` | 512（HS） / 64（FS） | 端点单包上限；OUT 按 MPS 收 |
| `AXK_CDC_ISR_COPY` | 64 | 中断回调内单次拷贝 ≤64 B，大包切片搬 |
| `AXK_CDC_RX_RING` / `TX_RING` | 32768 / 8192 | 收/发环形缓冲 |
| 背压 | RX 环空间 < MPS 时 **不 arm OUT** → 主机 OUT 被 NAK | 端到端流控，不丢字节 |
| 事件 | CONFIGURED / RESUME 重新 arm OUT；RESET / DISCONNECTED / SUSPEND 清 `rx_armed`、清环 | BL618 的 suspend 会复位 F0–F7/CXF FIFO，必须重 arm |
| 开关 | `usbcdc status` / `echo on|off` / `init` | 设备 shell 诊断 |

### 2.3 AiPi-OS 侧

- `axk_link`（`include/axk/comm/axk_link.h` + `lib/libaxk_core.a`，制品 v0.0.22）：
  与传输无关的数据链路；块规则只由 `total_len` 决定；`axk_link_t` ≈3.2 KB，**必须静态分配**。
- 平台契约 `axk_port.h`：`chan_open/chan_send/chan_recv`，其中 `AXK_CHAN_HOST` 是上位机通道；
  `len == 0` 不是错误（返回 0），`chan_recv` 非阻塞（0 = 暂无数据，<0 = 链路错误）。
- 产品侧适配（`app/link/axk_link_app.c`）：
  - 回环后端（M1 selftest）/ HOST 后端（CDC）通过统一 ops 分发，切换后端不重新 init（统计保持单调）；
  - `host` 后端把 `g_axk_port.chan_*` 包成 `axk_link_ops_t`；
  - 2 ms 轮询任务（HIGH）搬 RX 环 → `axk_link_feed`；主循环每 50 ms 也驱动一次；
  - 结算回调打印 `[link] xfer id=... reason=... len=... blks=... ok=1 crc=...`，并经 CDC 回一行
    `AXKLINK id=... reason=... len=... blks=... ok=... crc=...` 供 PC 工具断言；
  - 测试控制命令（空闲 100 ms 或卡住半传输 500 ms 才识别）：`AXK?` 查统计、`AXKRST` 清中途状态、
    `AXKSEND=<n>` 设备→主机批量发送（T15）。

### 2.4 PC 工具（`tools/`）

| 工具 | 用途 |
|---|---|
| `link_tool.py` | 向量自检（`vectors`/`selftest`）、`send --case/--file/--hex/--fault`、等设备摘要并校验 CRC |
| `cdc_echo_test.py` | CDC 原始回环 100 KB（M2a 验收） |
| `m4_fault_check.py` | 故障注入 8 项断言（结算原因 + 统计增量） |
| `t15_tx_backpressure.py` | 设备→主机背压（主机先停读，校验 Δtx_partial/Δtx_bytes 与载荷） |
| `t17_soak.py` | 1 h 长稳（周期性 200 KB） |

---

## 三、数据通路

```
PC (COM9)
  │  axk_link 帧（SOH/STX 数据块 + EOT，CRC16/XMODEM）
  ▼
USB-CDC OUT 0x04 ── ISR：按 MPS 收，按 64B 切片入 RX 环（32 KB）
  │                         └─ 环空间不足 → 不 arm OUT（主机 NAK，背压）
  ▼
2 ms 轮询任务：chan_recv → axk_link_feed → 块回调（跳过元数据 / 累计 CRC32）
  │                                   └─ 结算：on_xfer → 日志 + AXKLINK 摘要
  ▼
USB-CDC IN 0x83 ← TX 环（8 KB）← axk_link_send（T15 批量）或 摘要文本
```

- 块规则（AiPi-OS v0.0.21+）：剩余 >882 B 用长块（SOH 128 B 区 / 1022 B 载荷），否则短块（STX 1024 B 区 / 126 B 载荷）；
  块数只由 `total_len` 决定，与调用方如何分片 `send` 无关（v0.0.20 之前是“每次调用切块”，曾导致 BLK_MISMATCH）。
- 整包 CRC32：设备对各数据块 payload 增量计算（初值 0xFFFFFFFF，最终异或）后随摘要返回，与 PC `binascii.crc32` 一致。

---

## 四、测试环境与结果（2026-12-14）

### 4.1 环境

- 固件：产品仓 `f761b4d` + AiPi-OS 制品 v0.0.22（`lib/libaxk_core.a` 与 v0.0.21 逐字节相同）
- 串口：Seahi Serial MCP **WSL 分栏**打开 `/dev/ttyUSB0`（CH340，1,500,000，`terminalMode=false`，`lineEnding=crlf`）
- CDC：Windows COM9（`ffff:0002`，`AiPi-MagicV1 HOST`）
- 构建：`make`（preflight 42/42，tag=beta-v0.0.22，commit=9b43dff），`make ota` PASS

### 4.2 设备控制台（串口 MCP 读取）

```
[I] [usbcdc] ready (pid=0x0002, product=AiPi-MagicV1 HOST)
[I] link backend=host loopback=on testing=off loop_drop=0
[I] usbcdc ready=1 echo=0 tx_busy=0 rx=0 tx=0 drop=0
...（跑完全部 PC 测试后）
[I] usbcdc ready=1 echo=0 tx_busy=0 rx=660924 tx=207139 drop=0
[I] link stats rx_bytes=660672 rx_blocks=668 rx_eot=14 rx_crc_err=1 rx_blk_err=9
             desync=1034 short=1 tx_blocks=199 tx_bytes=199584 tx_partial=1 tx_err=0
             xfer_ok=10 xfer_bad=4 gaps=2
```

> `drop=0`：本次三轮 200 KB、M4 八项故障、T15 200 KB 设备→主机全部做完，CDC 接收环 0 丢弃。
> `xfer_ok=10` = 3 向量 + 3×200 KB + M4 8 项里的 2 个成功（none/burst）+ 2（short/eot 后的补发）等；
> `xfer_bad=4` = crc/drop/drop-last/blk 四个失败结算；`tx_bytes=199584` 即 T15 发送量，`tx_partial=1` 为背压短写。

### 4.3 板内自测（回环后端，验证 AiPi-OS 协议层；串口 MCP 读取）

```
[I] [link] T2-empty PASS len=0/0 blks=0/0 mismatch=0 blk_err=0 reason=0
[I] [link] T3-small PASS len=5/5 blks=1/1
[I] [link] T4-cross PASS len=200/200 blks=2/2 651KB/s
[I] [link] T5-200k PASS len=204800/204800 blks=204/204 1338KB/s
[I] [link] T6-wrap PASS len=307200/307200 blks=305/305 1308KB/s
[I] [link] M1-1000blk PASS len=1048576/1048576 blks=1027/1027 1341KB/s
[I] [link] selftest ALL PASS
```

### 4.4 USB-CDC 测试结果

**向量 A/B/C（PC → CDC → AiPi-OS，摘要校验）**

```
hello: id=0x0007 reason=0 len=5  blks=1 ok=1 crc=3610a686 PASS
empty: id=0x000b reason=0 len=0  blks=0 ok=1 crc=00000000 PASS
cross: id=0x1234 reason=0 len=200 blks=2 ok=1 crc=ed086180 PASS
```

**200 KB 随机文件（本次 3 轮，另有历史 20/20 与 1 h 长稳）**

```
run1 3.27s  id=0x0385 len=204800 blks=204 ok=1 crc=0d65fced PASS
run2 3.27s  id=0x0386 len=204800 blks=204 ok=1 crc=be659222 PASS
run3 3.27s  id=0x0387 len=204800 blks=204 ok=1 crc=c75460bc PASS
```

**M4 故障注入（`tools/m4_fault_check.py`，8/8 PASS，计数为每例独立增量）**

| 注入 | 结算 | 统计增量（关键项） |
|---|---|---|
| none | reason=0 OK | eot=1 xfers_ok=1 |
| crc（改数据帧 CRC16） | reason=4 GAP | crc_err=1 blk_err=9 desync=1029 gaps=1 xfers_bad=1 |
| drop（删中间块） | reason=4 GAP | gaps=1 eot=1 xfers_bad=1 |
| drop-last（删末块） | reason=2 LEN_MISMATCH | eot=1 xfers_bad=1 |
| blk（改元数据 total_blocks + 重算头/帧 CRC） | reason=3 BLK_MISMATCH | eot=1 xfers_bad=1 |
| burst（帧间插 4 字节垃圾） | reason=0 OK（重同步） | desync=4 xfers_ok=1 |
| short（EOT 只发一半） | 无结算 | short=1 desync=1；随后正常传 PASS |
| eot-miss（不发 EOT） | 无结算 | 无增量；随后正常传 PASS |

**T15 设备→主机背压**

```
[PASS] bytes=199584 frames=200 errors=0 payload=199584 short=578
       d_tx_partial=1 d_tx_bytes=199584 tx_err=0
```
（主机先停读 1.5 s，TX 环满后 `axk_link_send` 返回 TIMEOUT；随后读回并解码，载荷与 0..255 序列完全一致）

**其它**

- T14：200 KB 传输到 2 s 时复位板子（模拟拔出），主机侧 ClearCommError；重新枚举后
  cross 向量 `reason=0 crc=ed086180`，无串包（更早一轮实测）。
- T17：`tools/t17_soak.py` 连续 1 h，每轮 200 KB → **390/390 PASS**，60.1 min，1297 KB/min。
- 10 min 空闲：空闲后 hello 向量 PASS（crc=3610a686）。

---

## 五、开发中定位并修复的问题

| # | 现象 | 根因 | 修复 |
|---|---|---|---|
| 1 | T5/T6/M1 结算 BLK_MISMATCH（204800 B 收到 250 块 vs 声明 204） | v0.0.20 库按“每次 send 调用”切块；应用按 4096 B 发 | 产品侧先按库块规则喂（126/1022）；后来升级 v0.0.21 后库改为按 `total_len` 切块，根因消除 |
| 2 | 设备空闲时持续吐出 1.35 MB/s 的 0 字节 | TX `tx_kick` 在 `usbd_ep_start_write` 之后才推进读下标；HS 下 IN 完成中断先到 → 重入重发、下标双倍推进、wr-rd 下溢 | 临界区内先取包并推进读下标，启动写失败回滚；写完成回调续发 |
| 3 | 200 KB 传输偶发丢字节（GAP / 8~35 KB） | RX 环 8 KB 被突发打满；中断里 64 B 小传输反复挤 FIFO | RX 环 32 KB；OUT 按 MPS 收、64 B 切片搬；`arm` 前检查空间→NAK 背压；轮询任务提到 HIGH；主机 512 B/2 ms 节流 |
| 4 | 重枚举/唤醒后 RX 永久死 | `rx_armed` 标志在 RESET/DISCONNECTED/SUSPEND 未清；BL618 suspend 中断会复位 FIFO | 所有事件清 `rx_armed`，CONFIGURED/RESUME 重 arm；`usbd_ep_start_read` 失败也回清 |
| 5 | 控制命令可能误吞链路数据 | 早期按长度+字节直配，无空闲判定 | 加空闲门禁（无传输+100 ms 静默；卡住半传输 500 ms 兜底）；命令带 `AXK?`/`AXKRST`/`AXKSEND=` |
| 6 | 平台契约 `len==0` 被当错误 | 各通道实现顺序反了 | 先处理 `len==0` 返回 0，再判 NULL / ready、Flash 同理 |
| 7 | T15 只能用原始短写计数，和 AiPi-OS `tx_partial/tx_err` 对不上 | 绕过了 `axk_link` 发送路径 | AXKSEND 改走 `axk_link_begin/send/end`，按 126 B 块推；AXKSTATS 增 `tx_partial/tx_err/tx_bytes` |
| 8 | M4 缺 LEN_MISMATCH/BLK_MISMATCH 覆盖 | drop 只删最后块；无 meta 改块数用例 | 工具加 `drop-last` / `blk`（重算头 CRC 与帧 CRC），8/8 覆盖四类结算 |
| 9 | v0.0.21 引入 1022 B 攒块缓冲，实例 ≈3.2 KB | 库结构变化 | `axk_link_t` 仍为静态变量；文档同步 3.2 KB |

---

## 六、已知限制与后续

1. **Linux 主机未实测**：本报告证据均为 Windows（COM9）串口 + WSL 侧 CH340 诊断口。
2. **“拔插”是板级复位/重枚举**，不是物理拔线；T14 的中途复位等价于设备侧断连。物理拔插与主机挂起恢复仍建议补测。
3. `AXK?`/`AXKRST`/`AXKSEND=` 是测试控制命令，跑在空闲的 host 通道上（正常传输不受影响），产品化时应考虑移到独立通道或编译开关。
4. T15 的背压计数 `tx_partial` 是 AiPi-OS 制品统计；`bulk_short`（本泵 TIMEOUT 次数）与 `tx_partial` 口径不同，报告中分别列出。
5. 吞吐受主机侧节流与 UI 任务影响：当前 200 KB 约 1.3–3.3 s（取决于主机调度）；未追求极限速率（T16 要求 ≤5 s）。
6. 1 h 长稳只跑了一次（390 轮）；如需发布建议纳入 CI 或夜跑。
7. DDCP 版本对齐：本报告配套的 AiPi-OS 制品 v0.0.22 的 `ddcp_tag = v1.5.2`（与远程 AiPi-Magic-DDCP v1.5.2 一致），
   v1.5.2 相对 v1.5.1 仅新增 `docs/reviews`（协议头 `axk_ddcp*.h` 未变）。

---

## 七、复现步骤

```bash
# 1) 构建与烧录（WSL，产品仓）
cd /home/seahi/workspace/AiPi-MagicV1-RTOS
make                                    # preflight 42/42
make ota                                # 经 CH340 /dev/ttyUSB0 1.5M 烧录

# 2) 打开 Serial MCP 的 WSL 分栏（/dev/ttyUSB0, 1500000, terminalMode=false, lineEnding=crlf）
#    设备 shell 输入：
#      link info                 # backend=loop
#      link backend host         # 切到 AXK_CHAN_HOST
#      usbcdc status             # ready=1
#      link stats                # 统计

# 3) PC 侧（Windows，COM9）
cd <temp>\ota_win
python link_tool.py send --port COM9 --case hello
python link_tool.py send --port COM9 --case empty
python link_tool.py send --port COM9 --case cross
python link_tool.py send --port COM9 --file payload200k.bin --id 100 --wait 15
python m4_fault_check.py --port COM9
python t15_tx_backpressure.py --port COM9 --bytes 199584 --stall 1.5 --timeout 60
python t17_soak.py --port COM9 --minutes 60 --interval 6

# 4) 设备侧回环自测（串口，backend=loop）
#      link selftest             # T2–T6 + M1
```

**配套文件**：产品仓 `tools/link_tool.py`、`tools/cdc_echo_test.py`、`tools/m4_fault_check.py`、
`tools/t15_tx_backpressure.py`、`tools/t17_soak.py`、`docs/link-log.md`、`docs/link-plan.md`；
AiPi-OS 制品侧 `docs/host-link.md`、`include/axk/comm/axk_link.h`。
