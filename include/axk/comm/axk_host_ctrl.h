/**
 * @file    axk_host_ctrl.h
 * @brief   W2 host-control 设备侧状态机：program.prepare/result/activate/info
 * @author  Ai-Thinker AiPi 团队
 * @date    2026-12-22
 *
 * 只做 JSON 协议解码/参数校验/槽状态转换，不碰 USB、串口或任务：
 * 产品 link 层把完整的一帧 0x02 JSON 或 0x01 `.run` 交进来，拿回要发的响应/事件。
 * `program.result` 是独立事件；`program.activate` 的 ack 只表示已确认待复位，
 * `device.reboot` 置位 `reboot_requested`，由产品在发送响应后执行复位。
 * 也提供在线调试的 `cap.invoke`（回调分派）与 `capability.report`（分片事件）。
 */
#ifndef AXK_HOST_CTRL_H
#define AXK_HOST_CTRL_H

#include <stdint.h>

#include "axk/common/axk_config.h"
#include "axk/execution/axk_prog.h"
#include "axk/service/axk_slot.h"

/** @brief 控制 JSON 单条最大字节数（与 W0/W2 草案一致） */
#define AXK_HOST_CTRL_JSON_MAX      4096U

/** @brief host-control 协议版本 */
#define AXK_HOST_CTRL_PROTO_VER     1U

/** @brief capability.report 原始分片的最大字节数（base64 后仍在单条 JSON 4KiB 内） */
#define AXK_HOST_CTRL_REPORT_CHUNK  2048U

/** @brief capability.report 单份 JSON 的最大字节数（W0 最坏 13,614 B + NUL） */
#define AXK_HOST_CTRL_REPORT_MAX    13615U

/** @brief source 字符串最大长度（含 NUL） */
#define AXK_HOST_CTRL_SOURCE_MAX    24U

/**
 * @brief run.status 的运行态（由产品运行态层调用 axk_host_ctrl_set_runtime 更新）
 */
typedef enum axk_host_ctrl_run_state {
    AXK_HOST_CTRL_RUN_UNKNOWN  = 0, /**< 未上报 */
    AXK_HOST_CTRL_RUN_IDLE     = 1, /**< 空闲 */
    AXK_HOST_CTRL_RUN_STARTING = 2, /**< 正在启动/加载 */
    AXK_HOST_CTRL_RUN_RUNNING  = 3, /**< 运行中 */
    AXK_HOST_CTRL_RUN_STOPPED  = 4, /**< 已停止 */
    AXK_HOST_CTRL_RUN_FAULT    = 5  /**< 故障 */
} axk_host_ctrl_run_state_t;

/**
 * @brief run.status 的运行态快照（RAM，非持久化）
 */
typedef struct axk_host_ctrl_runtime {
    uint8_t  state;      /**< axk_host_ctrl_run_state_t */
    uint32_t runs;       /**< 本次启动的调度次数（产品统计） */
    uint32_t faults;     /**< 本次启动的故障次数（产品统计） */
    int32_t  last_diag;  /**< 最近诊断码（产品统计） */
    uint32_t uptime_ms;  /**< 本次启动的 uptime（产品运行态） */
} axk_host_ctrl_runtime_t;

/**
 * @brief cap.invoke 的产品侧分派回调
 *
 * @param[in]  user      注册时传入的上下文
 * @param[in]  source    来源（"power"/"CH1" 等），不可为空
 * @param[in]  plugin_id 插件编号
 * @param[in]  cap_id    能力编号
 * @param[in]  in        入参 value
 * @param[out] out       返回值，不可为空
 * @return     int32_t   AXK_OK 成功；其它值失败
 */
typedef int32_t (*axk_host_ctrl_cap_invoke_fn)(void *user, const char *source, uint8_t plugin_id,
                                               uint8_t cap_id, int16_t in, int16_t *out);

/**
 * @brief capability.report 的来源提供器（按 index 枚举全部 source）
 *
 * @param[in]  user  注册时传入的上下文
 * @param[in]  index 0 起的 source 序号；越界返回 AXK_ERROR 表示枚举结束
 * @param[out] source 稳定的 source 字符串（不超过 AXK_HOST_CTRL_SOURCE_MAX-1）
 * @param[out] buf    报告 JSON 缓冲（由 host_ctrl 提供，容量 cap）
 * @param[in]  cap    buf 容量（AXK_HOST_CTRL_REPORT_MAX）
 * @param[out] len    报告 JSON 字节数（不含 NUL）
 * @return     int32_t AXK_OK 成功；AXK_ERROR 结束/失败
 */
typedef int32_t (*axk_host_ctrl_report_fn)(void *user, uint16_t index, const char **source,
                                           char *buf, uint32_t cap, uint32_t *len);

/** @brief state.report 的来源提供器（按 index 枚举 source，返回仅含动态值的 state JSON） */
typedef axk_host_ctrl_report_fn axk_host_ctrl_state_report_fn;

/** @brief report_kind：capability.report 枚举中 */
#define AXK_HOST_CTRL_REPORT_KIND_CAP   1U
/** @brief report_kind：state.report 枚举中 */
#define AXK_HOST_CTRL_REPORT_KIND_STATE 2U

/**
 * @brief host-control 上下文（调用方静态分配；内部含 axk_prog_t 解码暂存，勿放窄栈）
 */
typedef struct axk_host_ctrl {
    axk_slot_t              *slot;              /**< 已 axk_slot_init 的槽实例 */
    uint8_t                  prepared;          /**< 1 = 已有 program.prepare 事务 */
    uint8_t                  reboot_requested;  /**< 1 = 发送响应后请复位 */
    uint16_t                 transfer_id;       /**< 当前事务的 axk_link xfer_id */
    uint32_t                 file_len;          /**< 当前事务长度 */
    uint32_t                 file_crc32;        /**< 当前事务整文件 CRC32 */
    uint32_t                 period_ms;         /**< 最近 prepare 的周期（v4 可 0=仅事件触发；待产品持久化） */
    uint8_t                  runfile_version;   /**< 当前事务 runfile 版本（2 / 3 / 4） */
    axk_host_ctrl_runtime_t  runtime;           /**< 产品运行态快照 */
    axk_prog_t               prog_scratch;      /**< decode 暂存，避免在栈上放大结构 */
    axk_host_ctrl_cap_invoke_fn cap_invoke_fn;  /**< cap.invoke 分派回调，可空 */
    void                    *cap_invoke_user;   /**< cap.invoke 回调上下文 */
    axk_host_ctrl_report_fn  report_fn;         /**< capability.report 来源提供器，可空 */
    void                    *report_user;       /**< report 回调上下文 */
    axk_host_ctrl_state_report_fn state_report_fn; /**< state.report 来源提供器，可空 */
    void                    *state_report_user; /**< state.report 回调上下文 */
    uint8_t                  report_kind;       /**< 当前枚举类型：CAP/STATE；0=无 */
    uint8_t                  report_active;     /**< 1 = 有未完成报告枚举 */
    uint16_t                 report_id;         /**< 当前 report 的编号（每份 +1） */
    uint16_t                 report_index;      /**< 当前 source 序号 */
    uint16_t                 report_seq;        /**< 当前分片序号 */
    uint16_t                 report_total;      /**< 当前报告总分片数 */
    uint32_t                 report_off;        /**< 当前分片起点 */
    uint32_t                 report_len;        /**< 当前报告总字节数 */
    char                     report_source[AXK_HOST_CTRL_SOURCE_MAX]; /**< 当前 source 副本 */
    char                    *report_buf;        /**< 报告 JSON 暂存（调用方提供，应放 PSRAM/静态区） */
    uint32_t                 report_buf_cap;    /**< report_buf 容量（至少 AXK_HOST_CTRL_REPORT_MAX） */
} axk_host_ctrl_t;

/**
 * @brief 初始化 host-control 上下文
 *
 * @param[out] ctx   上下文，不可为空
 * @param[in]  slot  已经 axk_slot_init 的槽实例，不可为空且 initialized=1
 * @return     int32_t AXK_OK 成功；AXK_ERROR 参数非法
 */
int32_t axk_host_ctrl_init(axk_host_ctrl_t *ctx, axk_slot_t *slot);

/**
 * @brief 处理一条完整的 0x02 JSON 控制请求，生成响应 JSON
 *
 * @param[in,out] ctx      上下文，不可为空
 * @param[in]     json     UTF-8 JSON 正文（不含 0x02 tag/NUL），不可为空
 * @param[in]     len      JSON 字节数，1..AXK_HOST_CTRL_JSON_MAX
 * @param[out]    out      响应缓冲，不可为空
 * @param[in]     out_cap  out 容量（含结尾 NUL）
 * @param[out]    out_len  响应字节数（不含 NUL），不可为空
 * @return        int32_t AXK_OK 已生成响应；AXK_ERROR 参数非法或 out 不足
 * @note  除参数错误外，协议错误也以 ok:false 响应返回；返回值只表示是否成功生成响应。
 */
int32_t axk_host_ctrl_handle_json(axk_host_ctrl_t *ctx, const char *json, uint32_t len,
                                  char *out, uint32_t out_cap, uint32_t *out_len);

/**
 * @brief 处理一次完整到达的 `.run` 正文（0x01 tag 已由产品剥离）
 *
 * @param[in,out] ctx         上下文，不可为空
 * @param[in]     transfer_id 本次 axk_link 的 xfer_id
 * @param[in]     data        程序字节，不可为空
 * @param[in]     len         字节数（1..AXK_RUNFILE_MAX）
 * @param[out]    out         `program.result` 事件 JSON 缓冲，不可为空
 * @param[in]     out_cap     out 容量（含结尾 NUL）
 * @param[out]    out_len     事件字节数（不含 NUL），不可为空
 * @return        int32_t AXK_OK 已生成事件；AXK_ERROR 参数非法或 out 不足
 * @note  先校验整文件 CRC32，再 axk_runfile_decode_ex，最后写非活动槽并 commit。
 */
int32_t axk_host_ctrl_handle_run(axk_host_ctrl_t *ctx, uint16_t transfer_id, const uint8_t *data,
                                 uint32_t len, char *out, uint32_t out_cap, uint32_t *out_len);

/**
 * @brief 更新 run.status 的运行态快照
 *
 * @param[in,out] ctx 上下文，不可为空
 * @param[in]     rt  运行态快照，不可为空
 * @return        void
 */
void axk_host_ctrl_set_runtime(axk_host_ctrl_t *ctx, const axk_host_ctrl_runtime_t *rt);

/**
 * @brief 查询是否已收到 device.reboot 请求
 *
 * @param[in] ctx 上下文，不可为空
 * @return    非0 表示已请求复位；0 表示未请求
 */
uint8_t axk_host_ctrl_reboot_requested(const axk_host_ctrl_t *ctx);

/**
 * @brief 清除 device.reboot 请求标志（产品执行复位前调用）
 *
 * @param[in,out] ctx 上下文，不可为空
 * @return        void
 */
void axk_host_ctrl_clear_reboot_requested(axk_host_ctrl_t *ctx);

/**
 * @brief 读取最近一次 program.prepare 的 period_ms
 *
 * @param[in] ctx 上下文，不可为空
 * @return    最近一次 prepare 的周期（0 表示尚未 prepare，或 v4 事件触发型未给 period_ms）
 */
uint32_t axk_host_ctrl_period_ms(const axk_host_ctrl_t *ctx);

/**
 * @brief 注册 cap.invoke 的产品侧分派回调（传 NULL 取消）
 *
 * @param[in,out] ctx  上下文，不可为空
 * @param[in]     fn   回调
 * @param[in]     user 透传上下文
 * @return        void
 */
void axk_host_ctrl_set_cap_invoke(axk_host_ctrl_t *ctx, axk_host_ctrl_cap_invoke_fn fn, void *user);

/**
 * @brief 注册 capability.report 的来源提供器（传 NULL 取消）
 *
 * @param[in,out] ctx  上下文，不可为空
 * @param[in]     fn   提供器
 * @param[in]     user 透传上下文
 * @return        void
 */
void axk_host_ctrl_set_cap_report(axk_host_ctrl_t *ctx, axk_host_ctrl_report_fn fn, void *user);

/**
 * @brief 由调用方提供 capability.report 的 JSON 暂存区（优先放 PSRAM，避免占内部 RAM）
 *
 * @param[in,out] ctx 上下文，不可为空
 * @param[in]     buf 暂存区；开启 report 时必须非空且容量 ≥ AXK_HOST_CTRL_REPORT_MAX
 * @param[in]     cap 字节容量
 * @return        int32_t AXK_OK 成功；AXK_ERROR 参数非法
 * @note  host_ctrl 不持有/不分配该内存；产品可用 .psram_noinit / psram heap 等平台方式分配。
 */
int32_t axk_host_ctrl_set_report_buffer(axk_host_ctrl_t *ctx, char *buf, uint32_t cap);

/**
 * @brief 启动一次 capability.report 枚举（连接建立后自动调用，或由请求 op 触发）
 *
 * @param[in,out] ctx 上下文，不可为空
 * @return        int32_t AXK_OK 已启动/正在枚举；AXK_ERROR 无 report 提供器
 */
int32_t axk_host_ctrl_start_capability_report(axk_host_ctrl_t *ctx);

/**
 * @brief 取 capability.report 的下一分片事件 JSON
 *
 * @param[in,out] ctx     上下文，不可为空
 * @param[out]    out     JSON 事件缓冲，不可为空
 * @param[in]     out_cap out 容量（含 NUL）
 * @param[out]    out_len 事件字节数；为 0 表示本次枚举已完成
 * @return        int32_t AXK_OK 成功（out_len=0 即结束）；AXK_ERROR 参数非法或 out 不足
 * @note  返回的事件是一条独立 axk_link transfer 的 0x02 载荷（除 tag 外）；调用方应循环调用直到
 *        out_len==0，再发其他控制响应。每片原始报告 ≤2048B，JSON 在 4097B 内。
 */
int32_t axk_host_ctrl_next_capability_report(axk_host_ctrl_t *ctx, char *out, uint32_t out_cap,
                                             uint32_t *out_len);

/**
 * @brief 注册 state.report 的来源提供器（传 NULL 取消）
 *
 * @param[in,out] ctx  上下文，不可为空
 * @param[in]     fn   提供器；每 source 输出只含动态值（cap/arg/raw/valid/ts_ms/stale）的 JSON
 * @param[in]     user 透传上下文
 * @return        void
 */
void axk_host_ctrl_set_state_report(axk_host_ctrl_t *ctx, axk_host_ctrl_state_report_fn fn,
                                    void *user);

/**
 * @brief 启动一次 state.report 枚举（state.request 触发，或连接后主动调用）
 *
 * @param[in,out] ctx 上下文，不可为空
 * @return        int32_t AXK_OK 已启动/正在枚举；AXK_ERROR 参数非法、无提供器或未设置 report buffer
 * @note 与 capability.report 共用调用方提供的 PSRAM report buffer 及 report_id 序号；同一时刻只跑一个枚举。
 */
int32_t axk_host_ctrl_start_state_report(axk_host_ctrl_t *ctx);

/**
 * @brief 取 state.report 的下一分片事件 JSON
 *
 * @param[in,out] ctx     上下文，不可为空
 * @param[out]    out     JSON 事件缓冲，不可为空
 * @param[in]     out_cap out 容量（含 NUL）
 * @param[out]    out_len 事件字节数；0 表示本次枚举已完成
 * @return        int32_t AXK_OK 成功（out_len=0 即结束）；AXK_ERROR 参数非法、类型不符或 out 不足
 * @note  事件形状与 capability.report 相同分片规则：event="state.report"、type="axk.state.report"、
 *        report_id/source/seq/total/offset/total_len/chunk(base64)。
 */
int32_t axk_host_ctrl_next_state_report(axk_host_ctrl_t *ctx, char *out, uint32_t out_cap,
                                        uint32_t *out_len);

#endif /* AXK_HOST_CTRL_H */
