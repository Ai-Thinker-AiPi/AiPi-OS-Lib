/**
 * @file    axk_ddcp_transport.h
 * @brief   DDCP 传输层：分帧 + 在途请求 + 超时重试 + 事件分发
 * @author  Ai-Thinker AiPi 团队
 * @date    2026-12-11
 *
 * 定位：把 `axk_ddcp_framer_*`（行装配）、`axk_ddcp_parse`（解析）、`axk_ddcp_build_*`（组装）
 *       三块接成一条可用的同步调用通道。不绑定具体串口：发送走调用方注入的回调，
 *       接收由调用方把字节喂进 `axk_ddcp_transport_feed()`。
 *
 * 线程模型（**可跨任务**）：
 *   - `axk_ddcp_transport_feed()` 由接收任务调用；**同一时刻只允许一个任务喂字节**
 *     （framer 不在 `lock` 保护范围内：多任务喂会让两条报文拼成一条）；
 *   - `axk_ddcp_transport_call()` 由业务任务调用，内部阻塞在 OSAL 信号量上；
 *   - 两者可并发：在途 id / 结果 / busy / 工具表由 `axk_ddcp_transport_t::lock` 保护，
 *     阻塞等待发生在锁外。**首版没有这把锁**，多线程压测直接出现"拿到别人的返回值"
 *     （见评估/DDCP_极限测试_2026-12-11.md）。
 *
 * @warning **禁止在中断上下文中调用本模块任何函数**：`feed()` 内部要取互斥量、
 *          要 `sem_give`，两者在 ISR 里都不是合法调用。正确做法是 ISR 只把字节推进
 *          自己的环形缓冲，由接收任务取走后调 `feed()`。
 *   - 同一时刻只允许一个在途请求（`busy` 保护），第二个调用直接返回 `AXK_ERROR`。
 *
 * 为什么只有一个在途请求：协议是一问一答，插件侧无需支持并发；单槽让超时、重试、
 * id 匹配都只有一条路径，少一类竞态。
 */
#ifndef AXK_DDCP_TRANSPORT_H
#define AXK_DDCP_TRANSPORT_H

#include <stdint.h>

#include "axk/comm/axk_ddcp.h"
#include "axk/common/axk_config.h"
#include "axk/common/axk_errcode.h"
#include "axk/execution/axk_cap.h"
#include "axk/kernel/axk_osal.h"

/** @brief 默认应答超时（毫秒）：115200 下一问一答约 12–25 ms，取 100 ms 留 4× 余量 */
#define AXK_DDCP_TIMEOUT_MS     100U

/** @brief 超时后的重发次数（含首次共 1+1 次） */
#define AXK_DDCP_RETRY_CNT      1U

/** @brief 一次能发出的最大字节数（分块发给 tx 回调，避免依赖 tx 的原子性） */
#define AXK_DDCP_TX_CHUNK       32U

/**
 * @brief 发送回调：把 len 字节交给底层通道
 *
 * @param[in] ctx 调用方上下文
 * @param[in] buf 字节缓冲
 * @param[in] len 字节数
 * @return    int32_t 实际发送字节数；< 0 表示失败
 * @note 实现方（产品侧适配层）负责加锁/串行化；本模块保证同一时刻只有一次发送。
 */
typedef int32_t (*axk_ddcp_tx_fn)(void *ctx, const uint8_t *buf, uint16_t len);

/**
 * @brief 事件回调：插件主动上报 `notifications/event`
 *
 * @param[in] ctx       调用方上下文
 * @param[in] plugin_id 插件编号
 * @param[in] cap_id    能力编号
 * @param[in] value     事件值
 */
typedef void (*axk_ddcp_event_fn)(void *ctx, uint8_t plugin_id, uint8_t cap_id, int16_t value);

/* 事件回调的执行约束（极限测试实测，违反会拖死整条接收链）：
 *   - 在**接收任务**里同步调用，回调期间不会继续分帧；
 *   - 禁止阻塞（sleep/等信号量/等另一个 DDCP 调用）——回调里再 call 会让接收线程
 *     等一个只有它自己能推进的应答，实测退化成 2×timeout 的假超时并让业务线程饿死；
 *   - 需要重活就自己入队，回调只做拷贝。 */

/**
 * @brief 调用失败的原因（设备侧本地归因，不进协议）
 *
 * @note  `call()` 只返回 AXK_OK/AXK_ERROR；要区分“链路断了”和“插件说不行”，
 *        用 `axk_ddcp_transport_last_reason()` 读最近一次失败的原因；
 *        插件的错误码用 `axk_ddcp_transport_error_code()`。
 */
typedef enum axk_ddcp_reason {
    AXK_DDCP_REASON_OK = 0,         /**< 成功 */
    AXK_DDCP_REASON_NOT_READY,      /**< 未初始化 / 参数非法 */
    AXK_DDCP_REASON_BUSY,           /**< 已有在途请求（等一会儿重试有救） */
    AXK_DDCP_REASON_SEND_FAIL,      /**< 发送失败（链路问题） */
    AXK_DDCP_REASON_TIMEOUT,        /**< 超时（含一次同 id 重发） */
    AXK_DDCP_REASON_DROPPED,        /**< 应答行被丢弃（坏行/超长/半行） */
    AXK_DDCP_REASON_PEER_ERROR,     /**< 插件回了 error（错误码见 error_code） */
    AXK_DDCP_REASON_NO_VALUE        /**< 插件回了 result 但没有 value */
} axk_ddcp_reason_t;

/**
 * @brief 传输层实例
 */
typedef struct axk_ddcp_transport {
    axk_ddcp_framer_t  framer;                  /**< 行装配器 */
    axk_mutex_t        lock;                   /**< 保护在途状态与结果，feed/call 共享 */
    axk_sem_t          done;                    /**< 应答到达 / 丢行 / 超时唤醒 */
    axk_ddcp_tx_fn     tx;                      /**< 发送回调，不可为空 */
    void              *tx_ctx;                  /**< 发送上下文 */
    axk_ddcp_event_fn  on_event;                /**< 事件回调，可为空 */
    void              *event_ctx;               /**< 事件上下文 */
    uint16_t           pending_id;              /**< 在途请求 id；0 表示空闲 */
    uint8_t            pending_kind;           /**< 在途请求类别：0=业务调用，1=tools/list */
    uint8_t            initialized;            /**< 1 表示 init 成功 */
    uint8_t            busy;                    /**< 1 表示有在途请求 */
    uint8_t            result_ok;               /**< 1 表示拿到了成功应答 */
    uint8_t            aborted;                 /**< 1 表示本请求已因丢行/错误中止 */
    int16_t            result_value;            /**< 应答值 */
    int32_t            error_code;              /**< 应答错误码（协议层失败） */
    uint32_t           next_id;                 /**< 下一个请求 id（1..65535 循环，不用 0） */
    uint32_t           drop_cnt;                /**< 累计丢行次数 */
    uint32_t           timeout_cnt;             /**< 累计超时次数 */
    uint32_t           stale_cnt;               /**< 累计"id 不匹配"的迟到应答 */
    axk_ddcp_reason_t  reason;                  /**< 最近一次调用的失败原因 */
    int32_t            last_error_code;         /**< 最近一次插件错误码（PEER_ERROR 时有意义） */
    uint32_t           tool_cnt;                /**< 最近一次 tools/list 提取到的条数 */
    uint32_t           tool_drop;               /**< 最近一次 tools/list 丢弃的条数（坏条目 + 溢出） */
    uint32_t           tool_bad;                /**< 其中：名称非法/缺字段（插件侧问题） */
    uint32_t           tool_ovf;                /**< 其中：合法但装不下（设备侧容量） */
    uint32_t           tool_meta_bad;           /**< 最近一次 tools/list 被忽略的非法元数据字段次数（不丢工具） */
    axk_ddcp_tools_page_t tools_page;            /**< v1.6：最近一页的解析摘要（含 nextCursor / meta_invalid） */
    uint8_t            tools_page_err;          /**< 1 = 最近一页解析失败（分页畸形/容量用尽；见到就停，不可重试） */
    char               server_name[AXK_DDCP_SERVER_INFO_MAX + 1U];    /**< initialize serverInfo.name（has_server_name=1 时有效） */
    char               server_version[AXK_DDCP_SERVER_INFO_MAX + 1U]; /**< initialize serverInfo.version（has_server_version=1 时有效） */
    uint8_t            has_server_name;         /**< 1 = serverInfo.name 已收到且合法 */
    uint8_t            has_server_version;      /**< 1 = serverInfo.version 已收到且合法 */
    axk_ddcp_tool_t    tools[AXK_DDCP_TOOLS_MAX]; /**< 最近一次 tools/list 的工具表（v1.6 起含元数据；最多 8 条） */
    char               manifest_reply[AXK_DDCP_LINE_MAX + 1U]; /**< v1.6.3：manifest/get 成功 result 原文副本 */
    uint32_t           manifest_reply_len;      /**< manifest_reply 字节数 */
    uint8_t            manifest_reply_ok;       /**< 1 = 有尚未被 manifest_get 取走的一页原文 */
} axk_ddcp_transport_t;

/**
 * @brief 初始化传输层
 *
 * @param[in,out] tp    实例，不可为空；**首次调用前必须零初始化**
 * @param[in]  tx       发送回调，不可为空
 * @param[in]  tx_ctx   发送上下文，可为空
 * @param[in]  on_event 事件回调，可为空（为空则丢弃事件，只计不报）
 * @param[in]  ev_ctx   事件上下文，可为空
 * @return     int32_t  AXK_OK 成功；AXK_ERROR 参数为空、信号量创建失败或 OSAL 未就绪
 * @note 依赖 `g_axk_osal` 已就绪（产品侧启动时先装 OSAL 再调本函数）。
 * @note 本函数用 `tp->initialized` 拒绝重复初始化，因此**读的是调用方给的内存**：
 *       静态/全局对象天然全零，栈对象必须 `memset` 后再调（否则第一次 init 可能被
 *       误判成"重复初始化"而失败）。重复调用返回 AXK_ERROR，不会破坏已建立的句柄。
 */
int32_t axk_ddcp_transport_init(axk_ddcp_transport_t *tp, axk_ddcp_tx_fn tx, void *tx_ctx,
                                axk_ddcp_event_fn on_event, void *ev_ctx);

/**
 * @brief 复位传输层状态（保留 tx/回调配置，清空在途请求与分帧器）
 *
 * @param[in,out] tp 实例，不可为空
 * @return        int32_t AXK_OK 成功；AXK_ERROR 参数为空
 * @note 在"链路确认断开"时调用：丢掉半行、作废在途请求，避免半帧与后续报文拼接。
 */
int32_t axk_ddcp_transport_reset(axk_ddcp_transport_t *tp);

/**
 * @brief 喂入收到的字节（由接收任务调用）
 *
 * @param[in,out] tp   实例，不可为空
 * @param[in]     buf  字节缓冲，不可为空
 * @param[in]     len  字节数，可为 0
 * @return        int32_t AXK_OK 成功；AXK_ERROR 参数为空或未初始化
 * @note  **一次调用里可能成行多条**：每成一条就地解析并分发，不会让上一条被下一条覆盖。
 *        丢行（超限/半行）会立即中止在途请求，调用方不必等满超时。
 */
int32_t axk_ddcp_transport_feed(axk_ddcp_transport_t *tp, const uint8_t *buf, uint32_t len);

/**
 * @brief 读最近一次调用的失败原因
 *
 * @param[in] tp 实例，不可为空
 * @return    axk_ddcp_reason_t 原因；成功或从未调用过为 AXK_DDCP_REASON_OK
 */
axk_ddcp_reason_t axk_ddcp_transport_last_reason(const axk_ddcp_transport_t *tp);

/**
 * @brief 读最近一次插件错误码
 *
 * @param[in] tp 实例，不可为空
 * @return    int32_t 插件返回的 error.code；非 PEER_ERROR 时为 0
 */
int32_t axk_ddcp_transport_error_code(const axk_ddcp_transport_t *tp);

/**
 * @brief 发起一次能力调用（阻塞直到应答或超时）
 *
 * @param[in,out] tp         实例，不可为空
 * @param[in]     plugin_id  插件编号
 * @param[in]     cap_id     能力编号
 * @param[in]     in         入参
 * @param[out]    out        出参，不可为空
 * @param[in]     timeout_ms 单次等待上限，0 表示用 AXK_DDCP_TIMEOUT_MS
 * @return        int32_t
 *                  - AXK_OK: 拿到成功应答，`*out` 有效
 *                  - AXK_ERROR: 参数为空、已有在途请求、发送失败、超时重发仍失败、
 *                               或插件返回 error / isError / 无 value
 * @note 超时后按 §5 约定**用同一 id 重发**一次：插件侧必须幂等。
 */
int32_t axk_ddcp_transport_call(axk_ddcp_transport_t *tp, uint8_t plugin_id, uint8_t cap_id,
                                int16_t in, int16_t *out, uint32_t timeout_ms);

/**
 * @brief 握手：initialize → notifications/initialized → tools/list → 注册能力
 *
 * @param[in,out] tp       实例，不可为空
 * @param[out]    reg      能力注册表，不可为空；为空表时执行"清空后重填"
 * @param[out]    count    成功登记的能力条数，可为空
 * @param[out]    dropped  tools/list 中被丢弃的条目数，可为空
 * @param[in]     timeout_ms 每次请求等待上限，0 表示用 AXK_DDCP_TIMEOUT_MS
 * @return        int32_t  AXK_OK 成功；AXK_ERROR 任一步失败
 * @note 注册的能力默认 `kind = AXK_CAP_ACTUATOR`（MCP 的 tools/list 不带 kind 语义）；
 *       `description` 作为别名写入，超长条目在 parse_tools 里已被丢弃并计数。
 */
int32_t axk_ddcp_transport_handshake(axk_ddcp_transport_t *tp, axk_cap_reg_t *reg,
                                     uint32_t *count, uint32_t *dropped, uint32_t timeout_ms);

/**
 * @brief 按插件枚举并登记（V1c 契约 §A）：只把 tools/list 中该 plugin_id 的条目写进注册表
 *
 * @param[in,out] tp        实例，不可为空
 * @param[out]    reg       能力注册表，不可为空；**不清空**已有条目（可对多个插件依次调用）
 * @param[in]     plugin_id 要枚举的插件编号（0..255）
 * @param[out]    count     本次成功登记的条数，可为空
 * @param[out]    dropped   tools/list 丢弃条数（解析丢弃 + 登记失败；被过滤的不计），可为空
 * @param[in]     timeout_ms 每次请求等待上限，0 表示用 AXK_DDCP_TIMEOUT_MS
 * @return        int32_t   AXK_OK 成功；AXK_ERROR 任一步失败
 * @note 握手步骤与 `axk_ddcp_transport_handshake()` 相同（initialize → notification → tools/list），
 *       区别是：本入口不清空注册表、只登记 plugin_id 匹配的条目。
 *       限制（DDCP v1.5.2）：`tools/list` 尚无 `params.plugin_id` 过滤，共总线多插件同时应答时
 *       设备只能取第一个应答；本入口只是对收到的 `tools[]` 做过滤登记。DDCP 仓补上协议过滤后
 *       语义不变、才真正按需询问单个插件（见 docs/v1c-contract.md）。
 */
int32_t axk_ddcp_transport_handshake_plugin(axk_ddcp_transport_t *tp, axk_cap_reg_t *reg,
                                            uint8_t plugin_id, uint32_t *count, uint32_t *dropped,
                                            uint32_t timeout_ms);

/**
 * @brief 把传输层接到能力层（非 COMPUTE 能力的远程出口）
 *
 * @param[in] tp 传输层实例；传空表示解除绑定（远程能力恢复为"明确失败"）
 * @return    int32_t AXK_OK 成功
 * @note  建立 comm → execution 的唯一桥接：能力层只认函数指针，不感知 DDCP。
 *        产品侧在 `axk_ddcp_transport_init()` 之后调用一次即可。
 */
int32_t axk_ddcp_transport_attach_cap(axk_ddcp_transport_t *tp);

/**
 * @brief 取最近一次 initialize 解析到的 serverInfo（插件名 / 版本）
 *
 * @param[in]  tp      实例，不可为空
 * @param[out] name    插件名指针；未收到/未知时写 NULL；可为空
 * @param[out] version 插件版本指针；未收到/未知时写 NULL；可为空
 * @return     int32_t AXK_OK 成功；AXK_ERROR tp 为空
 * @note v1.6 起从 initialize 的 result.serverInfo.name/version 取（各 ≤24 B，NUL 结尾）；指向实例内
 *       固定缓冲，下次握手/重建前有效。has_*=0 或字段非法时返回 NULL（＝未知，不要用别名/默认值顶替）。
 */
int32_t axk_ddcp_transport_server_info(const axk_ddcp_transport_t *tp, const char **name,
                                       const char **version);

/**
 * @brief 最近一次 tools/list 被忽略的非法元数据字段次数（v1.6）
 *
 * @param[in] tp 实例，可为空
 * @return    uint32_t 计数（未知/空返回 0）；只读，不丢工具（非法字段只是置未知）
 */
uint32_t axk_ddcp_transport_tool_meta_bad(const axk_ddcp_transport_t *tp);

/**
 * @brief 拉取插件级展示 manifest（DDCP v1.6.3 的可选方法 manifest/get）
 *
 * @param[in,out] tp         传输层实例（已完成握手），不可为空
 * @param[out]    out        结果缓冲，不可为空；返回前会先清零
 * @param[in]     timeout_ms 每页等待上限（0 表示 AXK_DDCP_TIMEOUT_MS）
 * @return        int32_t    AXK_OK = 收齐至少 1 个合法字段的完整 manifest；
 *                           AXK_ERROR = 参数非法/未初始化/忙碌、旧插件无 manifest（-32601）、
 *                           超时/丢行/页面解析失败/游标非法或重复/字段溢出/没有任何合法字段
 * @note  v1.6.3 新增；是**可选**展示元数据，需在握手完成后单独调用（不在 handshake 内自动发）。
 *        内部按 header 页 + fields 页顺序走 `axk_ddcp_manifest_iter_*`（最多 9 页），逐页成功后
 *        才累积到 out；任一页失败/重复游标/超页则整体返回 AXK_ERROR 并清零 out（调用方按
 *        “没有 manifest → generic”兜底，不影响已有工具枚举/调用/会话）。
 *        错误原因仍可用 `axk_ddcp_transport_last_reason()` / `axk_ddcp_transport_error_code()` 读；
 *        旧插件或未配置 manifest 的插件通常返回 PEER_ERROR + error_code=-32601。
 *        字段内坏条目按 DDCP 规范丢弃（其余保留）；`out->field_cnt==0` 不算成功。
 */
int32_t axk_ddcp_transport_manifest_get(axk_ddcp_transport_t *tp, axk_ddcp_manifest_t *out,
                                        uint32_t timeout_ms);

#endif /* AXK_DDCP_TRANSPORT_H */
