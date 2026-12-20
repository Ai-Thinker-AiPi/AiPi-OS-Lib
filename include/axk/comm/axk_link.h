/**
 * @file    axk_link.h
 * @brief   上位机数据链路：与具体传输无关的字节流 → 带完整性校验的数据块
 * @author  Ai-Thinker AiPi 团队
 * @date    2026-12-14
 *
 * 定位：上位机通道**不绑定 USB-CDC**。主机可能是 USB-CDC、UART、WiFi(TCP) 或仿真桩，
 *       差异全部收敛到 `axk_link_ops_t`（谁提供字节流谁实现它）；本模块只负责
 *       "字节流 → 校验 → 整块交给上层"，不实现任何具体传输，也不依赖芯片 SDK。
 *
 * 传输格式：XMODEM-1K 块结构（固件下载的常规格式），**去掉 ACK/NAK 握手**。
 *   起始字节决定数据区长度：
 *     SOH(0x01) → 数据区 128 字节
 *     STX(0x02) → 数据区 1024 字节
 *     EOT        → 3 字节标记（0x04 + CRC16(0x04)），表示一次传输结束（见 AXK_LINK_EOT_LEN）
 *   一帧的完整布局：
 *     +--------+--------+--------+--------------------+--------------+
 *     | SOF 1B | blk 1B | ~blk1B | data(128 或 1024)  | CRC16 2B(BE) |
 *     +--------+--------+--------+--------------------+--------------+
 *   数据区布局（前 2 字节是自描述长度，解决"XMODEM 靠文件长度才知道边界"的问题）：
 *     +---------+---------+---------------+-------------------+
 *     | len_hi  | len_lo  | payload(len)  | 0x1A 填充到区尾   |
 *     +---------+---------+---------------+-------------------+
 *   CRC16 = CRC16/XMODEM（poly 0x1021，init 0），**只覆盖数据区**（与标准 XMODEM 一致，
 *   不覆盖 blk / ~blk）；blk 与 ~blk 互为反码，用来快速剔除错位。
 *
 * 为什么不要 ACK/NAK：设备与主机是一问一答以外的纯数据流场景，加握手就要维护窗口、
 *   超时、重传三套状态；完整性由"块级 CRC16 + 上层整包 CRC32/MD5"两级保证，丢块由
 *   块号缺口暴露（`on_block` 给出 1..255 循环的块号），重传策略留给上层决定。
 *
 * @warning **只借用 XMODEM 的块结构，与 XMODEM/YMODEM 工具（sx/rx、SecureCRT 等）不互通**：
 *          数据区首 2 字节是长度头（标准接收端会把整块数据区写盘，得到被污染的文件）、
 *          末尾用 0x1A 填充、块号 255 之后回到 1（标准是 0）、EOT 带 CRC 不是单字节。
 *          把本模块接进通用固件下载工具会**静默写坏文件**，绝对不是"兼容 XMODEM"。
 *          完整性判定也不要只看 EOT：本层只保证"每一块内容字节没错"，
 *          "一次传输是否收全"必须由上层用总长/总块数/传输 id 之类的元数据自证。
 *
 * 线程模型：
 *   - `axk_link_feed()` / `axk_link_poll()` 由**同一个**接收任务调用（单生产者）；
 *     多任务并发喂字节会让两帧拼在一起；
 *   - `axk_link_send()` 由发送方调用，**调用方负责串行化**（本模块不加锁，保持零 OSAL 依赖）；
 *   - `on_block` / `on_eot` 在接收方上下文同步执行：**禁止阻塞**，
 *     **禁止在回调里调用任何 `axk_link_*` 函数**——重入 `feed()` 会让内层解析把同一帧
 *     再交付一遍，外层随后按整帧长度丢弃的却是后续帧的字节。回调期间本模块会阻止
 *     `feed()` 重入并返回 `AXK_ERROR`，但**其它入口不做保护**，契约上仍需调用方遵守；
 *   - **禁止在中断里调用**任何需要阻塞的路径：ISR 只把字节推进自己的环形缓冲，
 *     由接收任务取走后调用 `axk_link_feed()`。
 *
 * 内存：`axk_link_t` 约 2.1 KB（收发各一个最大帧缓冲，全双工必须同时持有），
 * **必须静态分配或放在全局区**；放进 4 KB 任务栈会溢出。
 * （带元数据的传输还要一个 1022 字节的攒块缓冲，实例总大小约 3.2 KB。）
 *
 * 错误可观测性：`axk_link_stats_get()` 给出 rx_bytes / rx_blocks / rx_crc_err /
 *   rx_blk_err / rx_desync / rx_short / tx_blocks 等计数。**丢字节不再只表现为"偶发超时"**：
 *   坏帧进 `rx_crc_err`，错位进 `rx_desync`，半帧进 `rx_short`。
 */
#ifndef AXK_LINK_H
#define AXK_LINK_H

#include <stdint.h>

#include "axk/common/axk_errcode.h"

/** @brief 帧起始字节：数据区 128 字节（短块，用于最后一帧） */
#define AXK_LINK_SOH            0x01U

/** @brief 帧起始字节：数据区 1024 字节（长块，默认） */
#define AXK_LINK_STX            0x02U

/** @brief 传输结束标记的首字节 */
#define AXK_LINK_EOT            0x04U

/**
 * @brief 传输结束标记的完整长度：首字节 + 2 字节 CRC16
 *
 * @note **必须带 CRC**（评审 P0）：重同步是"逐字节丢、逐字节重找"，如果裸 `0x04`
 *       就算 EOT，那么数据区里任何一个 `0x04`（固件镜像里到处都是）在错位后都会
 *       触发假"传输结束"。实测：3000 字节载荷全填 0x04、只丢帧头 1 字节 → 假 EOT 1022 次。
 *       CRC 覆盖的就是首字节本身，等价于一个 3 字节魔数，误判率 1/65536。
 *       这也是与标准 XMODEM 的又一处偏离：标准 EOT 是单字节 0x04。
 */
#define AXK_LINK_EOT_LEN        3U

/* ---------------- 传输元数据（完整性的第二层） ---------------- */

/** @brief 元数据块魔数第 1 字节 */
#define AXK_LINK_XFER_MAGIC0    0xA9U

/** @brief 元数据块魔数第 2 字节 */
#define AXK_LINK_XFER_MAGIC1    0x4CU

/** @brief 元数据块版本 */
#define AXK_LINK_XFER_VER       1U

/**
 * @brief 元数据块载荷长度（固定）
 *
 * @note 布局（大端）：
 *       `magic0 magic1 ver | transfer_id(2) | total_len(4) | total_blocks(2) | hdr_crc16(2)`，
 *       共 13 字节；`hdr_crc16` = CRC16/XMODEM 覆盖前 11 字节。
 *       元数据块是**一次传输的第 1 块**（整块只装元数据，不夹数据），随后才是数据块。
 */
#define AXK_LINK_XFER_HDR_LEN   13U

/** @brief 数据区填充字节（XMODEM 习惯值 SUB） */
#define AXK_LINK_PAD            0x1AU

/** @brief 短块数据区长度 */
#define AXK_LINK_BLOCK_SHORT    128U

/** @brief 长块数据区长度 */
#define AXK_LINK_BLOCK_LONG     1024U

/** @brief 数据区最大长度 */
#define AXK_LINK_BLOCK_MAX      AXK_LINK_BLOCK_LONG

/** @brief 数据区前的长度头字节数（len_hi + len_lo） */
#define AXK_LINK_LEN_HDR        2U

/** @brief 一帧最大字节数：SOF + blk + ~blk + 数据区 + CRC16 */
#define AXK_LINK_FRAME_MAX      (1U + 2U + AXK_LINK_BLOCK_MAX + 2U)

/** @brief 短块可承载的最大载荷字节数 */
#define AXK_LINK_PAYLOAD_SHORT  (AXK_LINK_BLOCK_SHORT - AXK_LINK_LEN_HDR)

/** @brief 长块可承载的最大载荷字节数 */
#define AXK_LINK_PAYLOAD_LONG   (AXK_LINK_BLOCK_LONG - AXK_LINK_LEN_HDR)

/**
 * @brief 半帧超时默认值（毫秒）：收了一半后超过该时长没有新字节，当前候选帧作废
 *
 * @note 取值依据：这是"**字节间**空闲"阈值，不是整帧传输时间；但合法发送方也可能
 *       中途停顿——1024 字节块在 9600 baud 下要 1.07 s，WiFi/TCP 段间停顿上百毫秒
 *       也常见。取 100 ms 会把正常停顿时误判成断流（丢整块），所以默认放到 500 ms。
 *       链路更慢或更抖时由 `axk_link_cfg_t::half_frame_timeout_ms` 上调。
 */
#define AXK_LINK_HALF_FRAME_MS  500U

/**
 * @brief 后端字节流契约：USB-CDC / UART / WiFi 各实现一份，内核不感知具体传输
 *
 * 长度语义（与平台契约一致）：
 *   - `len == 0` 不是错误：`send` / `recv` 返回 0，且不得解引用缓冲指针；
 *   - `len > 0` 时缓冲指针由调用方保证非空；
 *   - `send` 返回实际写入字节数（**允许短写**，本模块会重新切块续发）；
 *     `< 0` 表示本次发送失败；
 *   - `recv` **非阻塞**：返回实际读到的字节数，0 表示暂无数据，`< 0` 表示链路错误。
 */
typedef struct axk_link_ops {
    /** @brief 打开链路（连接建立/端口打开），可为空表示无需打开 */
    int32_t (*open)(void *ctx);

    /** @brief 关闭链路，可为空 */
    int32_t (*close)(void *ctx);

    /** @brief 发送字节，返回实际写入字节数（短写合法），< 0 失败 */
    int32_t (*send)(void *ctx, const uint8_t *buf, uint16_t len);

    /** @brief 非阻塞接收字节，返回实际字节数；0 = 暂无数据，< 0 = 链路错误 */
    int32_t (*recv)(void *ctx, uint8_t *buf, uint16_t len);
} axk_link_ops_t;

/**
 * @brief 收到一个校验通过的数据块
 *
 * @param[in] ctx  注册时给的上下文
 * @param[in] blk  块号（1..255 循环）；上层可用它检测丢块（不连续）
 * @param[in] data 载荷，仅在回调期间有效
 * @param[in] len  载荷字节数（≤ AXK_LINK_PAYLOAD_LONG）
 * @note **只交付数据块**：带元数据的一次传输（`axk_link_begin/end`）里，元数据块由本层
 *       内部解析与结算（**不会触发本回调**）；数据块块号从 2 开始（首块 1 是元数据块），
 *       255 之后回到 1——回绕后的 1 号数据块照常回调。裸发送（不调 begin/end）没有元数据块，
 *       块号 1 起的数据块全部回调。
 *       **不要依赖"元数据块到达"来清空/切换上层缓冲**：要按传输分段，用 `on_xfer`（结算回调）
 *       或 `on_block` 里块号是否回退/新传输首个数据块判断。
 */
typedef void (*axk_link_block_fn)(void *ctx, uint8_t blk, const uint8_t *data, uint16_t len);

/**
 * @brief 收到 EOT：一次传输结束
 *
 * @param[in] ctx 注册时给的上下文
 */
typedef void (*axk_link_eot_fn)(void *ctx);

/**
 * @brief 一次"带元数据的传输"的结算结果
 */
typedef enum axk_link_xfer_reason {
    AXK_LINK_XFER_OK = 0,       /**< 收全：字节数、块数、无缺口、都相符 */
    AXK_LINK_XFER_NO_HEADER,    /**< 没收到元数据块（丢的是第 1 块） */
    AXK_LINK_XFER_LEN_MISMATCH, /**< 收到的字节数不等于声明的总长 */
    AXK_LINK_XFER_BLK_MISMATCH, /**< 收到的块数不等于声明的总块数 */
    AXK_LINK_XFER_GAP,          /**< 块号不连续（中间丢了块） */
    AXK_LINK_XFER_UNFINISHED    /**< 之后迟迟没有 EOT（由上层用超时判，本层不出这个值） */
} axk_link_xfer_reason_t;

/**
 * @brief 传输结算回调：一次传输结束（EOT）时给出"收全没有、为什么没"
 *
 * @param[in] ctx      注册时给的上下文
 * @param[in] xfer_id  发送方声明的传输 id
 * @param[in] reason   结算结果；AXK_LINK_XFER_OK 表示收全
 * @param[in] got_len  实际收到的载荷字节数（诊断用）
 * @param[in] got_blks 实际收到的数据块数（诊断用）
 * @note **只在用了 `axk_link_begin()`/`axk_link_end()` 的传输上回调**；
 *       裸 `axk_link_send()`（不声明元数据）不会触发，本层也就无法证明收全。
 */
typedef void (*axk_link_xfer_fn)(void *ctx, uint16_t xfer_id, axk_link_xfer_reason_t reason,
                                 uint32_t got_len, uint32_t got_blks);

/**
 * @brief 链路统计：全部为累计值，`axk_link_reset()` 不清零
 */
typedef struct axk_link_stats {
    uint32_t rx_bytes;      /**< 收到的原始字节数 */
    uint32_t rx_blocks;     /**< 校验通过的接收块数（**含元数据块**；on_block 只对数据块回调） */
    uint32_t rx_eot;        /**< 收到的 EOT 次数 */
    uint32_t rx_crc_err;        /**< 【事件】帧到尾但 CRC16 不匹配（位翻转/噪声） */
    uint32_t rx_blk_err;        /**< 【事件】块号反码不匹配 / 块号为 0 / 长度头非法 */
    uint32_t rx_desync_bytes;   /**< 【字节】为重新同步而丢掉的字节数（**所有**丢弃都记在这里） */
    uint32_t rx_short_events;   /**< 【事件】半帧超时（同一次卡住只计一次，不按字节累加） */
    uint32_t tx_blocks;     /**< 已发出的块数 */
    uint32_t tx_bytes;      /**< 已发出的载荷字节数（不含帧头与填充） */
    uint32_t tx_partial;    /**< **正常短写**次数（后端写走了一部分，本模块续发成功） */
    uint32_t tx_err;        /**< **硬失败**次数（后端返回 ≤0，含"一个字节也没写出去"） */
    uint32_t tx_xfers;      /**< 【事件】已完成的传输次数（`axk_link_end` 成功） */
    uint32_t rx_xfers_ok;   /**< 【事件】结算为"收全"的传输次数 */
    uint32_t rx_xfers_bad;  /**< 【事件】结算为"没收全"的传输次数 */
    uint32_t rx_xfer_gaps;  /**< 【事件】块号不连续次数（丢块的直接证据） */
} axk_link_stats_t;

/**
 * @brief 初始化配置
 */
typedef struct axk_link_cfg {
    /** @brief 半帧超时（毫秒），0 表示用 AXK_LINK_HALF_FRAME_MS */
    uint16_t half_frame_timeout_ms;
} axk_link_cfg_t;

/**
 * @brief 链路实例（静态分配，不含堆）
 *
 * @note 字段一律通过本模块的函数改写；直接改字段会导致收发状态错乱。
 */
typedef struct axk_link {
    const axk_link_ops_t *ops;                     /**< 后端契约，不可为空 */
    void                 *ops_ctx;                 /**< 后端上下文 */
    axk_link_block_fn     on_block;                /**< 块回调，可为空 */
    axk_link_eot_fn       on_eot;                  /**< EOT 回调，可为空 */
    void                 *sink_ctx;                /**< 回调上下文 */
    uint8_t               rbuf[AXK_LINK_FRAME_MAX];/**< 收帧缓冲（最多一帧） */
    uint8_t               tbuf[AXK_LINK_FRAME_MAX];/**< 发帧缓冲（静态，避免占任务栈） */
    uint16_t              rlen;                    /**< 收帧缓冲内已有字节数 */
    uint32_t              last_rx_ms;              /**< 最近一次收到字节的时刻 */
    uint16_t              half_frame_ms;           /**< 半帧超时 */
    uint8_t               initialized;             /**< 1 = init 成功 */
    uint8_t               tx_blk;                  /**< 下一个发送块号（1..255） */
    uint8_t               last_rx_blk;             /**< 最近一次收到的块号（诊断用） */
    uint8_t               stalled;                 /**< 1 = 当前"半帧卡住"事件已计入 rx_short（同一次卡住只计一次） */
    uint8_t               in_cb;                   /**< 1 = 正在执行块/EOT 回调（禁止回调内重入） */
    uint8_t               fill[AXK_LINK_PAYLOAD_LONG]; /**< 发送攒块缓冲：块只由 total_len 决定，与调用方怎么切 send 无关 */
    uint16_t              fill_len;                 /**< 攒块缓冲里已有字节数 */
    uint16_t              fill_want;                /**< 当前这一块的目标长度（开始攒块时冻结，避免中途变化） */
    uint8_t               tx_from_fill;             /**< 1 = 待发帧来自攒块缓冲（重试成功后要清空攒块） */
    uint8_t               tx_is_header;             /**< 1 = 待发帧是元数据块（重试成功后要清 hdr_pending） */
    uint32_t              tx_xfer_used;             /**< 本次传输已被接收（已写入帧或已进攒块缓冲）的载荷字节数 */
    uint32_t              tx_retry_skip;            /**< 上次因背压失败时已从调用方取走的字节数：重试要跳过 */
    uint16_t              tx_off;                   /**< 待发帧已写出的字节数 */
    uint16_t              tx_len;                   /**< 待发帧总字节数；0 = 没有待发帧 */
    uint16_t              tx_acct;                  /**< 该帧已计入调用方数据的载荷字节数（重试时跳过） */
    uint8_t               tx_blk_next;              /**< 待发帧的块号（冲完才推进 tx_blk） */
    uint16_t              tx_xfer_id;               /**< 本次传输 id（begin 声明） */
    uint32_t              tx_xfer_len;              /**< 本次传输总长（begin 声明） */
    uint16_t              tx_xfer_blocks;           /**< 本次传输总块数（begin 算出） */
    uint8_t               tx_xfer_active;           /**< 1 = 正在发一次传输 */
    uint8_t               tx_hdr_pending;           /**< 1 = 元数据块还没发出去 */
    uint16_t              rx_xfer_id;               /**< 接收中的传输 id */
    uint32_t              rx_xfer_len;              /**< 接收中的声明总长 */
    uint16_t              rx_xfer_blocks;           /**< 接收中的声明总块数 */
    uint32_t              rx_got_len;               /**< 已收到的数据字节数 */
    uint16_t              rx_got_blocks;            /**< 已收到的数据块数 */
    uint16_t              rx_gaps;                  /**< 本次传输内的块号缺口数 */
    uint8_t               rx_xfer_active;           /**< 1 = 已收到元数据块，正在收数据 */
    uint8_t               rx_expected_blk;          /**< 期望的下一块块号 */
    axk_link_xfer_fn      on_xfer;                  /**< 传输结算回调，可为空 */
    void                 *xfer_ctx;                 /**< 传输回调上下文 */
    axk_link_stats_t      st;                      /**< 累计统计 */
} axk_link_t;

/**
 * @brief 初始化链路（只绑定后端，不做任何收发）
 *
 * @param[in,out] l       实例，不可为空
 * @param[in]     ops     后端契约，不可为空且 `ops->send` / `ops->recv` 必须实现
 * @param[in]     ops_ctx 后端上下文，可为空
 * @param[in]     on_block 数据块回调，可为空（为空则只计数不交付）；元数据块不回调
 * @param[in]     on_eot  EOT 回调，可为空
 * @param[in]     sink_ctx 回调上下文，可为空
 * @param[in]     cfg     配置，可为空（用默认半帧超时）
 * @return        int32_t AXK_OK 成功；AXK_ERROR 参数非法
 * @note 依赖 OSAL / 平台表为 0：本模块是纯逻辑，时间由调用方传入。
 * @note **init 会清零实例（含全部统计）**。链路重建要保留历史计数时，改用
 *       `axk_link_reset()`（只清收发状态）。
 */
int32_t axk_link_init(axk_link_t *l, const axk_link_ops_t *ops, void *ops_ctx,
                      axk_link_block_fn on_block, axk_link_eot_fn on_eot, void *sink_ctx,
                      const axk_link_cfg_t *cfg);

/**
 * @brief 换绑回调（不清统计、不动收发状态）
 *
 * @param[in,out] l        实例，不可为空
 * @param[in]     on_block 块回调，可为空
 * @param[in]     on_eot   EOT 回调，可为空
 * @param[in]     sink_ctx 回调上下文，可为空
 * @return        int32_t  AXK_OK 成功；AXK_ERROR 实例为空或未初始化
 */
int32_t axk_link_set_sink(axk_link_t *l, axk_link_block_fn on_block, axk_link_eot_fn on_eot,
                          void *sink_ctx);

/**
 * @brief 打开链路（转调 `ops->open`）
 *
 * @param[in,out] l 实例，不可为空
 * @return        int32_t AXK_OK 成功；`ops->open` 为空视为无需打开；AXK_ERROR 失败
 */
int32_t axk_link_open(axk_link_t *l);

/**
 * @brief 关闭链路（转调 `ops->close`）
 *
 * @param[in,out] l 实例，不可为空
 * @return        int32_t AXK_OK 成功；AXK_ERROR 失败
 */
int32_t axk_link_close(axk_link_t *l);

/**
 * @brief 发送一段任意数据（自动切块 + 加帧 + 校验）
 *
 * @param[in,out] l    实例，不可为空
 * @param[in]     data 数据，len > 0 时不可为空
 * @param[in]     len  字节数，可为 0（不发任何帧，返回 AXK_OK）
 * @return        int32_t
 *                  - AXK_OK: 全部块都已交给后端（允许后端短写，本函数续发）
 *                  - AXK_TIMEOUT: 后端返回 0（**背压**，本次一个字节也没写出去）。
 *                    调用方**用同一段 data/len 再调一次**即可续发：本模块保留该帧的写出偏移，
 *                    并记住"上次已经从这段缓冲里取走了多少字节"，重试时先冲掉待发帧、再跳过这些字节。
 *                    **不要**在这时改发别的数据，否则语义错位（要换数据先 `axk_link_reset()`）。
 *                  - AXK_ERROR: 参数非法、未初始化或后端发送失败
 * @note 块号序列：**1..255 递增，255 之后回到 1，0 永远非法**（收端拒收块号 0，
 *       计入 `rx_blk_err`）。这与标准 XMODEM 的 255→0 不同，上层做连续性检查时
 *       请按"上一块 +1，超过 255 归 1"判断，不要按 mod 256。
 * @note 块大小按"线上字节更少"选：≤882 字节用 128 字节短块拆（133×N），
 *       883 字节以上用 1024 长块（1029）；块号 1..255 循环递增（跳过 0）。
 *       调用方负责串行化：本函数不加锁。
 * @note 后端 `send` 返回 0 视为**硬失败**（计入 `tx_err`）：此时线上可能已经留下
 *       半截帧，调用方应先 `axk_link_reset()` 再重发整块，否则接收方会用后续字节
 *       去凑那半帧。
 */
int32_t axk_link_send(axk_link_t *l, const uint8_t *data, uint32_t len);

/**
 * @brief 发送 EOT（一次传输结束）
 *
 * @param[in,out] l 实例，不可为空
 * @return        int32_t AXK_OK 成功；AXK_ERROR 参数非法或后端失败
 */
int32_t axk_link_send_eot(axk_link_t *l);

/**
 * @brief 传输入口 A：把收到的字节喂进链路（接收任务调用）
 *
 * @param[in,out] l      实例，不可为空
 * @param[in]     buf    字节缓冲，len > 0 时不可为空
 * @param[in]     len    字节数，可为 0
 * @param[in]     now_ms 当前毫秒时刻（由调用方提供，本模块不取时钟）
 * @return        int32_t AXK_OK 成功；AXK_ERROR 参数非法或未初始化
 * @note 一次调用里可能成多块：逐块校验并交付，不会让上一块被下一块覆盖。
 * @note 追加新字节之前会先判"已有半帧是否过期"：过期则只丢队首 1 字节并重扫，
 *       **不会把整段残留清空**（那会连带丢掉后面已完整、CRC 正确的帧）。
 */
int32_t axk_link_feed(axk_link_t *l, const uint8_t *buf, uint32_t len, uint32_t now_ms);

/**
 * @brief 传输入口 B：从后端拉取字节并组帧（接收任务调用）
 *
 * @param[in,out] l      实例，不可为空
 * @param[in]     now_ms 当前毫秒时刻
 * @return        int32_t AXK_OK 成功（含"暂无数据"）；AXK_ERROR 参数非法/未初始化/后端读失败
 * @note 每次调用只做一轮 `recv` → `feed` → 半帧超时检查，不阻塞、不退避；
 *       节奏（多久 poll 一次）由调用方按链路类型决定。
 */
int32_t axk_link_poll(axk_link_t *l, uint32_t now_ms);

/**
 * @brief 半帧超时检查（可与 poll 分开调用）
 *
 * @param[in,out] l      实例，不可为空
 * @param[in]     now_ms 当前毫秒时刻
 * @return        int32_t AXK_OK 成功；AXK_ERROR 参数非法或未初始化
 * @note 收到一半后超过 `half_frame_ms` 没有新字节：**只丢弃队首 1 字节**并重新解析
 *       （后面的合法帧照常交付），同一次卡住只累加一次 `rx_short`，被丢字节计入
 *       `rx_desync`。不做的话，一次断流后的半帧会和下一帧拼在一起，制造持续的 CRC 错误。
 */
int32_t axk_link_tick(axk_link_t *l, uint32_t now_ms);

/**
 * @brief 复位收发状态（保留统计与后端绑定）
 *
 * @param[in,out] l 实例，不可为空
 * @return        int32_t AXK_OK 成功；AXK_ERROR 参数非法或未初始化
 * @note 用于"链路确认断开"：丢半帧、块号归 1；统计不清零（累计值仍有诊断价值）。
 */
int32_t axk_link_reset(axk_link_t *l);

/**
 * @brief 开始一次带元数据的传输（声明总长，供接收端证明"收全"）
 *
 * @param[in,out] l         实例，不可为空
 * @param[in]     xfer_id   传输 id（由上层分配，接收端原样回给结算回调）
 * @param[in]     total_len 本次传输的载荷总字节数
 * @return        int32_t
 *                  - AXK_OK: 已登记；元数据块会在下一次 `send()`/`end()` 时发出
 *                  - AXK_TIMEOUT: 上一次的待发帧还没冲完（背压），稍后重试
 *                  - AXK_ERROR: 参数非法、未初始化，或上一次传输还没 `end()`
 * @note 只有走过 `begin` → `send`（可多次）→ `end` 的传输，接收端才能给出
 *       `AXK_LINK_XFER_OK`（收全）的结算；裸 `send()` 的数据流本层无法证明完整性。
 *       元数据块是本次传输的第 1 块（块号 1），只装 13 字节元数据。
 */
int32_t axk_link_begin(axk_link_t *l, uint16_t xfer_id, uint32_t total_len);

/**
 * @brief 结束一次传输：冲完待发帧 + 补发元数据块（若还没有）+ 发结束标记
 *
 * @param[in,out] l 实例，不可为空
 * @return        int32_t AXK_OK 成功；AXK_TIMEOUT 背压（稍后重试）；AXK_ERROR 参数/状态非法
 * @note 没调用过 `begin` 时等价于 `axk_link_send_eot()`。
 */
int32_t axk_link_end(axk_link_t *l);

/**
 * @brief 注册传输结算回调
 *
 * @param[in,out] l  实例，不可为空
 * @param[in]     fn 回调，可为空（为空则只计数不回调）
 * @return        int32_t AXK_OK 成功；AXK_ERROR 参数非法或未初始化
 */
int32_t axk_link_set_xfer_sink(axk_link_t *l, axk_link_xfer_fn fn, void *ctx);

/**
 * @brief 按本层切块规则算一次传输会切成多少个数据块
 *
 * @param[in] total_len 载荷总字节数
 * @return    uint16_t  数据块数（不含元数据块；total_len == 0 时为 0）
 * @note 上位机侧要用同一套规则复算并核对元数据块里声明的 `total_blocks`。
 *       规则：剩余 ≤882 字节用 128 字节块（每块载荷 ≤126），其余用 1024 字节块（≤1022）。
 */
uint16_t axk_link_count_blocks(uint32_t total_len);

/**
 * @brief 读取统计（只读指针，不拷贝）
 *
 * @param[in] l 实例，不可为空
 * @return      const axk_link_stats_t* 统计；参数为空返回空指针
 */
const axk_link_stats_t *axk_link_stats_get(const axk_link_t *l);

#endif /* AXK_LINK_H */
