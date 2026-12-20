# 上位机数据链路（axk_link）说明

> 适用版本：内核 `fc60a61` 及以后（协议随 `axk_link.h` 演进）
> 代码：`include/axk/comm/axk_link.h`、`src/components/comm/link/axk_link.c`
> 工具：`tools/link/axk_link_tool.py`（Python 参考实现）、`tools/link/axk_link_vectors.c`（与 C 实现对拍）

---

## 一、它是什么、不是什么

| 是 | 不是 |
|---|---|
| **与具体传输无关**的数据链路：把字节流整理成带校验的数据块 | **不是** USB-CDC / UART / WiFi 的驱动或连接管理 |
| 负责**块级完整性**（CRC16）与**传输级完整性判据**（元数据 + 结算） | 不做重传、不做流控、不做 ACK（发送方不需要等任何应答） |
| 上位机协议格式的唯一定义处 | 不负责"上位机应用层语义"（谁发的、干什么，由应用自己解释载荷） |

上位机可能是 USB-CDC、UART、WiFi(TCP) 或仿真桩，**差异全部收敛到 `axk_link_ops_t`**：

```c
typedef struct axk_link_ops {
    int32_t (*open)(void *ctx);                                  /* 可为空：常开链路 */
    int32_t (*close)(void *ctx);                                 /* 可为空 */
    int32_t (*send)(void *ctx, const uint8_t *buf, uint16_t len); /* 允许短写/背压 */
    int32_t (*recv)(void *ctx, uint8_t *buf, uint16_t len);       /* 非阻塞：0 = 暂无 */
} axk_link_ops_t;
```

> ⚠️ **与 XMODEM/YMODEM 工具不互通**。本格式借用了 XMODEM 的块结构，但有四处偏离：
> 数据区前 2 字节是长度头、数据区用 `0x1A` 填充、块号 255 之后回到 **1**（标准是 0）、
> 结束标记带 CRC（标准是裸 `0x04`）。把本模块接进 `sx/rx`、SecureCRT 一类工具会**静默写坏文件**。

---

## 二、线格式（逐字节）

### 2.1 数据块

```
+--------+--------+--------+------------------------------+----------------+
| SOF 1B | blk 1B | ~blk1B | data area (128 或 1024 字节) | CRC16 2B (BE)  |
+--------+--------+--------+------------------------------+----------------+
   SOH=0x01 → data area 128
   STX=0x02 → data area 1024

data area 布局：
+--------+--------+------------------+----------------------------+
| len_hi | len_lo | payload(len)     | 0x1A 填充到 data area 末尾 |
+--------+--------+------------------+----------------------------+
```

- `blk`：块号，**1..255 递增，255 之后回到 1，0 永远非法**。接收端收到 `blk == 0` 记坏块。
- `~blk`：`blk` 的按位取反，接收端必须校验 `blk ^ ~blk == 0xFF`（错位的第一道筛子）。
- `CRC16`：**只覆盖 data area**（与标准 XMODEM 一致，不含 SOF/blk/~blk），大端存放。
- `len`：真实载荷长度，大端；短块合法上界 126，长块 1022。

### 2.2 元数据块（一次传输的第 1 块）

```
块号固定 1，数据区固定 128（SOH），整块只装元数据，不夹数据：

data area = [00 0D] + 元数据 13 字节 + 0x1A 填到 128
元数据（大端）：
  +0   magic0  = 0xA9
  +1   magic1  = 0x4C
  +2   version = 0x01
  +3..4  transfer_id   (2B)
  +5..8  total_len     (4B)  本次传输的载荷总字节数
  +9..10 total_blocks  (2B)  数据块个数（不含元数据块本身）
  +11..12 hdr_crc16    (2B)  CRC16/XMODEM 覆盖前 11 字节
```

**识别规则**：`blk == 1` 且当前没有接收中的传输，且 `len == 13`，且 magic/version/头 CRC 全对。
任何一条不满足 → 按普通数据块处理（裸发送的第一块也是 1 号块，不能误吞）。

`total_blocks` 必须与发送端切块规则一致（`axk_link_count_blocks()`）：

| 剩余字节数 | 块大小 | 每块载荷上限 |
|---|---|---|
| ≤ 882 | 128（SOH） | 126 |
| > 882 | 1024（STX） | 1022 |

### 2.3 结束标记（EOT）

```
+--------+------------------+
| 0x04   | CRC16(0x04) 2B BE|
+--------+------------------+
```

CRC16 覆盖首字节 `0x04` 本身，等价于一个 3 字节魔数。**裸 `0x04` 不是结束标记**——
重同步时数据区里任何 `0x04` 都不得触发"传输结束"。

### 2.4 CRC16/XMODEM

poly `0x1021`，init `0x0000`，MSB first，不反射、不异或输出：

```c
uint16_t crc16_xmodem(const uint8_t *p, uint32_t n)
{
    uint16_t crc = 0x0000U;
    for (uint32_t i = 0; i < n; i++) {
        crc ^= (uint16_t)((uint16_t)p[i] << 8);
        for (uint32_t k = 0; k < 8; k++) {
            crc = ((crc & 0x8000U) != 0U) ? (uint16_t)((crc << 1) ^ 0x1021U) : (uint16_t)(crc << 1);
        }
    }
    return crc;
}
```

校验向量：`crc16("123456789") == 0x31C3`。

---

## 三、一次传输怎么发

```c
axk_link_begin(l, xfer_id, total_len);   /* 声明 id 与总长；总块数由本层算出 */
axk_link_send(l, chunk1, n1);            /* 第一块自动是元数据块 */
axk_link_send(l, chunk2, n2);            /* 可多次 */
axk_link_end(l);                         /* 冲完待发帧 → 补元数据块（若未发）→ 发 EOT */
```

- 不调 `begin/end`、只用 `send()` 也可以：那是裸数据流，**本层无法证明收全**。
- `begin` 与 `end` 都可能返回 `AXK_TIMEOUT`（后端背压）：**稍后原样重试同一调用**即可；
  待发帧与偏移由本层保存，线上不会留半截帧。
- 元数据块不夹数据，所以背压重试永远不会误跳过调用方的字节。
- **块只由 `total_len` 决定，与调用方把数据拆成几次 `send()` 无关**：发送侧有 1022 字节的
  攒块缓冲，攒满一块才发（块长规则见 §2.2）。所以 `send` 可以一次传全部、也可以任意分片，
  线上字节与块号完全一致；反过来说，**接收端不允许依赖"发送方的一次 `send`"来划分块**。
- `end()` 要求已经发满声明的 `total_len`：没发够（或发超了）直接返回 `AXK_ERROR`，不会生成
  "接收端必然报 `BLK_MISMATCH`"的流。
- 传输中任何一次 `send`/`end` 返回 `AXK_TIMEOUT` 后，**必须拿同一段 `data`/`len` 再调一次**：
  本层会先冲掉待发帧，再跳过"上次已经从这段缓冲里取走"的字节（已进攒块缓冲的也算取走），
  因此重试不会重复发块。

---

## 四、接收端怎么结算

收到 EOT 时按下列顺序判定（`axk_link_xfer_fn` 回调 / `rx_xfers_*` 统计）：

| 结果 | 条件 | 上层该怎么做 |
|---|---|---|
| `AXK_LINK_XFER_OK` | 字节数、块数、块号连续性全对 | 接受数据 |
| `AXK_LINK_XFER_GAP` | 块号不连续（中间丢块） | 丢弃本次、按自己的策略重传 |
| `AXK_LINK_XFER_LEN_MISMATCH` | 实收字节数 ≠ 声明总长 | 同上（尾部丢块/多收） |
| `AXK_LINK_XFER_BLK_MISMATCH` | 实收块数 ≠ 声明总块数 | 同上 |
| `AXK_LINK_XFER_NO_HEADER` | 收到数据块但没收到元数据块（丢首块） | 丢弃本次、重传 |

> 「迟迟没有 EOT」本层不判——那是上层的传输超时（建议 ≥ 2× 整包线时长）。

**回调契约（`on_block` 收什么）**：

- `on_block` **只交付数据块**。带元数据的一次传输（`axk_link_begin/end`）里，元数据块由本层
  内部解析并计入结算，**不会触发 `on_block`**；数据块块号从 2 开始（1 号留给元数据块），
  255 之后回到 1——回绕后的 1 号数据块照常回调。裸发送（不调 `begin/end`）没有元数据块，
  块号 1 起的数据块全部回调。
- **不要依赖"元数据块到达"来清空/切换上层缓冲**（板级实测踩过：以为元数据块会回调来清缓冲，
  结果跨传输累计）：要按传输分段，用 `on_xfer` 结算回调，或在 `on_block` 里按新传输的首个
  数据块/块号回退判断（产品仓最终按"新传输首个数据块"清空，见制品库
  `docs/board-test-m5-m6-report.md` §四）。
- 统计 `rx_blocks` **包含**元数据块，`on_block` 只对数据块回调，两者数不相等：
  例 hello（5 字节）= 1 元数据 + 1 数据 → `rx_blocks==2`，`on_block` 只被调 1 次、载荷 5 字节。

---

## 五、接收端状态机与重同步

1. **找起始字节**：`SOH` / `STX` / `EOT`；其它字节一律丢弃并计入 `rx_desync_bytes`。
2. **收全一帧**：按起始字节定长度（133 / 1029 字节），不足则等；超过半帧超时（默认 500 ms）
   没新字节 → **只丢队首 1 字节**后重扫（不整缓冲清空，后面的合法帧照常交付）。
3. **校验**：`blk ^ ~blk == 0xFF`、`blk != 0`、CRC16、长度头 ≤ 块容量；任一失败 → 丢 1 字节重扫。
4. **队首是伪 STX 时的向前试探**：帧未收全但后面已有完整短帧时，本层最多向后探 32 个候选，
   命中就丢前缀立即交付（否则 1 字节噪声会让后面所有帧不可见）。
5. **块号连续性**：按"上一块 +1、255 后回到 1"检查，缺口计 `rx_xfer_gaps`。

---

## 六、后端适配（`axk_link_ops_t`）

| 返回值 | 语义 | 本层行为 |
|---|---|---|
| `send` > 0 | 实际写出的字节数（**允许短写**） | 续发剩余部分，`tx_partial++` |
| `send` == 0 | **背压**（TX FIFO 满 / TCP 窗口 0） | 保留偏移、返回 `AXK_TIMEOUT`，等调用方重试 |
| `send` < 0 | 硬失败 | `tx_err++`、返回 `AXK_ERROR`（线上可能已有半帧，重发前先 `axk_link_reset()`） |
| `recv` > 0 | 实际读到的字节数（**必须 ≤ 请求长度**） | 直接喂解析器 |
| `recv` == 0 | 暂无数据（**不是错误**） | 正常返回，仍做半帧超时检查 |
| `recv` < 0 | 链路错误 | 返回 `AXK_ERROR`，仍做半帧超时检查 |

- `recv` **必须非阻塞**；`open/close` 可为空（常开链路）。平台表没有 `chan_close`，
  用 `g_axk_port.chan_*` 适配时 `close` 直接返回 `AXK_OK`（样例见 `port_sample/aipi_os_link_sample.c`）。
- **ISR 不要直接调 `axk_link_feed()`**：ISR 只推自己的环形缓冲，由接收任务取走后喂。
- **回调里禁止调用本模块任何函数**（`feed/send` 会返回 `AXK_ERROR`），也禁止阻塞。

---

## 七、参数取值建议

| 参数 | 建议 | 依据 |
|---|---|---|
| `half_frame_ms` | 500 ms 起；9600 baud 或 WiFi 抖动大时上调 | 它是"**字节间**空闲"阈值；1024 字节块在 9600 baud 下的整帧时长 ≈ 1.07 s |
| 接收任务节奏（`poll` 间隔） | UART/CDC：≤ 5 ms；WiFi：收到可读事件就调 | 一次 `poll` 只取一轮（≤256 字节），1024 块需要多次 |
| 实例存放 | **必须 static/全局**（`axk_link_t` 约 3.2 KB，含 1022 字节攒块缓冲） | 4 KB 任务栈放不下 |
| 发送串行化 | 调用方保证同一时刻只有一个发送者 | 本模块不加锁（零 OSAL 依赖） |
| 多实例 | **可并存**：每个 `axk_link_t` ≈3.2 KB 静态内存，状态全在实例内、无静态可变全局；两实例交错收发/统计/复位互不影响（`test_link` case46） | 多条链路（如插件口 + 调试口）各用一个实例 |

---

## 八、统计字段（排障先看这里）

| 字段 | 单位 | 含义 / 典型现象 |
|---|---|---|
| `rx_bytes` | 字节 | 收到的原始字节数（含帧头与填充） |
| `rx_blocks` | 事件 | 校验通过的接收块数（**含元数据块**；`on_block` 只对数据块回调，次数可能比它少） |
| `rx_crc_err` | 事件 | 帧到尾但 CRC16 不匹配 → 位翻转/噪声 |
| `rx_blk_err` | 事件 | 块号反码错、块号 0、长度头非法、元数据块头非法 |
| `rx_desync_bytes` | 字节 | 为重新同步丢掉的字节（**所有**丢弃都记这里，可做字节闭合对账） |
| `rx_short_events` | 事件 | 半帧超时（同一次卡住只计一次） |
| `rx_eot` | 事件 | 收到的结束标记数 |
| `rx_xfers_ok` / `rx_xfers_bad` | 事件 | 结算为收全 / 没收全的传输数 |
| `rx_xfer_gaps` | 事件 | 块号缺口数（**丢块的直接证据**） |
| `tx_blocks` / `tx_bytes` | 块 / 字节 | 成功发出的块数 / 载荷字节数 |
| `tx_partial` / `tx_err` | 事件 | 正常短写续发次数 / 硬失败次数（两者必须分开看） |
| `tx_xfers` | 事件 | 完成的传输数（`end` 成功） |

---

## 九、标准向量（与实现逐字节一致）

三个向量由 C 实现（`tools/link/axk_link_vectors.c`）与 Python 参考实现
（`tools/link/axk_link_tool.py vectors`）**逐字节对拍过**。上位机实现应能复现它们。

### 向量 A：空传输 —— `xfer_id=11`、载荷 0 字节（136 字节）

```
01 01 FE 00 0D A9 4C 01 00 0B 00 00 00 00 00 00 6C 7F 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A
1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A
1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A
1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A
1A 1A 1A 83 AE 04 40 84
```

关键字段：`blk=01`、`~blk=FE`、`len=0x000D`、`magic= A9 4C 01`、`id=0x000B`、
`total_len=0`、`total_blocks=0`、`hdr_crc=0x6C7F`、帧尾 CRC=`0x83AE`、EOT=`04 40 84`。

### 向量 B：`xfer_id=7`、载荷 `"hello"`（5 字节，269 字节 = 元数据块 + 1 数据块 + EOT）

```
01 01 FE 00 0D A9 4C 01 00 07 00 00 00 05 00 01 C5 C5 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A
1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A
1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A
1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A
1A 1A 1A 83 AE 01 02 FD 00 05 68 65 6C 6C 6F 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A
1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A
1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A
1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A 1A
1A 1A 1A 1A 1A 1A 1A 1A 5B 23 04 40 84
```

关键字段：元数据块 `total_len=0x00000005`、`total_blocks=0x0001`、`hdr_crc=0xC5C5`；
数据块 `blk=02`、`~blk=FD`、`len=0x0005`、载荷 `68 65 6C 6C 6F`、尾部 CRC=`0x5B23`；EOT 同上。

### 向量 C：`xfer_id=0x1234`、载荷 `00..C7`（200 字节，402 字节 = 元数据块 + 2 数据块 + EOT）

不全文列出（13 行），生成方式：

```bash
python3 tools/link/axk_link_tool.py vectors        # 三个向量全文
python3 tools/link/axk_link_tool.py encode --id 0x1234 --data $(python3 -c "print(bytes(range(200)).hex())")
```

可核对的字段：元数据块 `id=12 34`、`total_len=00 00 00 C8`、`total_blocks=00 02`、`hdr_crc=A2 1D`；
数据块 `blk=02/03`、`~blk=FD/FC`、`len=00 7E / 00 4A`；总长 402 字节。

### 与实现对拍

```bash
# 仓库根目录
gcc -std=c99 -I include -I config tools/link/axk_link_vectors.c \
    build-lin-t/libaxk_core.a -o /tmp/axk_link_vectors
/tmp/axk_link_vectors            > /tmp/c_vectors.txt
python3 tools/link/axk_link_tool.py vectors > /tmp/py_vectors.txt
diff /tmp/c_vectors.txt /tmp/py_vectors.txt && echo "C 与参考实现一致"
```

---

## 十、真机验证清单（产品仓执行，本仓只提供判据）

> 接线与驱动归产品仓；本仓提供 `port_sample/aipi_os_link_sample.c` 作为
> `g_axk_port.chan_*` 的适配样例。全部通过判据要求"注入后变红"。
>
> **已实测**：产品仓已在 AiPi-MagicV1（BL618DG）上用 USB-CDC 跑通本链路
> （`f761b4d`，报告在制品库 `docs/usb-cdc-dev-report.md`：向量 A/B/C、200 KB 20+3 轮、
> 故障注入 8/8、设备→主机背压、1 h 长稳 390/390）。下表保留为判据与覆盖面检查。

| 编号 | 用例 | 步骤 | 判据 |
|---|---|---|---|
| **HL1** | 回环（不接 PC） | 任务里 `send` 200 字节 → 把线上字节直接 `feed` 回同一实例 | `on_xfer` 收到 `OK`；`rx_got_len==200`；`rx_xfers_ok==1` |
| **HL2** | 实链路单向 | PC：`axk_link_tool.py encode --id 7 --data <hex>` 逐字节发；设备把收到的块打日志 | 设备侧 `rx_blocks==2`（含元数据块；`on_block` 只回调 1 次、5 字节载荷）、结算 `OK`；PC 侧 `decode` 回读一致 |
| **HL3** | 丢 1 字节 | PC 发送前删掉流中任意 1 字节（避开帧头） | 设备**不挂死**，`rx_crc_err` 或 `rx_desync_bytes` 增长，后续传输仍能结算 `OK` |
| **HL4** | 丢整块 | PC 发送前删掉一个数据块（133/1029 字节） | 结算为 `GAP`（中间块）或 `BLK_MISMATCH`/`LEN_MISMATCH`（尾部块） |
| **HL5** | 丢首块 | 删掉元数据块 | 结算为 `NO_HEADER`，且不误当"收全" |
| **HL6** | 背压 | 后端 `send` 前 N 次返回 0（FIFO 满） | `send/end` 返回 `AXK_TIMEOUT`；重试后线上**恰好**完整帧、无半截帧；`tx_err==0` |
| **HL7** | 长稳 | 连续 100 次 4 KB 传输（可 PC 侧循环） | `rx_xfers_ok==100`、`rx_xfers_bad==0`、无复位、任务栈不下降 |
| **HL8** | 半帧超时 | 发一帧的一半后静默 1 s 再发完整帧 | 前半帧被丢弃（`rx_short_events` 增长），完整帧照常交付 |

排障指引：先看 `rx_desync_bytes` 是否暴涨（错位）、`rx_crc_err`（噪声）、`rx_xfer_gaps`（丢块）；
`tx_partial` 高但 `tx_ok` 正常 = 链路挤牙膏（正常），`tx_err` 增长 = 后端真的写不出去。

---

## 十一、已知边界（必须知道，否则会误判）

1. **无 ACK**：发送方不知道接收方是否收全。块层无法自愈"字节级位移"——位移之后只能靠 CRC 丢块，
   由上层决定重传；本层能做到的是**如实报告**（`GAP` / `NO_HEADER` / 长度块数不符）。
2. **EOT 不是完整证明**，只表示"发送方认为发完了"；完整性看结算结果。
3. **块号回绕**：数据块 255 之后回到 1，与元数据块的 1 号块靠"当前是否在传输中"区分，
   上位机实现必须照此判断。
4. **裸发送模式**（不 `begin/end`）不产生结算，本层不承担完整性判断。
5. **元数据块不交付 `on_block`**（见 §四"回调契约"）：`on_block` 只收数据块；`rx_blocks`
   统计含元数据块，不能用回调次数去对 `rx_blocks`。
