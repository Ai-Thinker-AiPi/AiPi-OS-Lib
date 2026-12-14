/**
 * @file    axk_console.h
 * @brief   调试控制台（console）：按行输入、命令表、键值文本输出（不依赖 printf、无动态内存）
 * @author  Ai-Thinker AiPi 团队
 * @date    2026-12-14
 *
 * 定位（docs/console-logdump-contract.md v1.0）：
 *   - 内核提供**行装配 + 命令分派 + 键值文本输出**；输入/输出通道由消费仓注入：
 *     `axk_console_feed()` 喂字节（谁收谁喂），`write` 回调收文本（谁发谁接 → link/UART）；
 *   - 内建命令表冻结：`help / state / param / slot / diag / link`（只读快照，不修改状态/参数）；
 *   - 消费仓可用 `axk_console_register()` 追加扩展命令（最多 AXK_CONSOLE_CUSTOM_MAX 个）；
 *     **console 与 logdump 互不依赖**：需要把 logdump 暴露成命令时，由消费仓注册一个
 *     自定义命令（内部调 `axk_logdump_snapshot` 再用 `axk_console_write` 输出）；
 *   - 解析与输出全部用内置十进制/十六进制格式化，**不调用 printf/snprintf**；
 *   - 单生产者：feed 与命令执行在任务上下文调用；`write` 回调不得阻塞、不得回调 console；
 *   - 实例 `axk_console_t` 约 0.4 KB，必须静态分配。
 */
#ifndef AXK_CONSOLE_H
#define AXK_CONSOLE_H

#include <stdint.h>

#include "axk/common/axk_errcode.h"
#include "axk/comm/axk_link.h"
#include "axk/service/axk_diag.h"
#include "axk/service/axk_param.h"
#include "axk/service/axk_slot.h"
#include "axk/service/axk_state.h"

/** @brief 输入单行最大字节数（不含换行；超过则整行丢弃并计数） */
#define AXK_CONSOLE_LINE_MAX    128U

/** @brief 命令名最大字节数（含结尾零） */
#define AXK_CONSOLE_NAME_MAX    12U

/** @brief 可注册的扩展命令数（内建 6 个之外） */
#define AXK_CONSOLE_CUSTOM_MAX  4U

/** @brief 控制台实例（前向声明；定义见下） */
typedef struct axk_console axk_console_t;

/**
 * @brief 输出回调：把一段文本交给通道（link/UART/测试缓冲）
 *
 * @param[in] ctx  注册时给的上下文
 * @param[in] text 文本，不可为空
 * @param[in] len  字节数
 * @return    int32_t AXK_OK 已收下；其它值 = 写失败（计入 write_errors，不阻塞重试）
 * @note 回调必须非阻塞、不得再调用 console 的 feed/register；可以是 link 的发送缓冲追加等。
 */
typedef int32_t (*axk_console_write_fn)(void *ctx, const char *text, uint32_t len);

/**
 * @brief 取当前毫秒时刻（可选）：仅 `diag` 命令算 uptime 用
 *
 * @param[in] ctx 注册时给的上下文
 * @return    uint32_t 当前毫秒
 */
typedef uint32_t (*axk_console_now_fn)(void *ctx);

/**
 * @brief 命令处理函数
 *
 * @param[in,out] c    控制台实例，用于 `axk_console_write` 输出
 * @param[in]     args 命令名之后的参数文本（已去前导空格、无换行；可为空串）
 * @param[in]     ctx  注册时给的上下文
 * @return        int32_t AXK_OK 成功；AXK_ERROR 失败（errors++；错误文本由处理函数自己输出）
 */
typedef int32_t (*axk_console_cmd_fn)(axk_console_t *c, const char *args, void *ctx);

/**
 * @brief 控制台后端的对象指针（谁提供实例谁填；可为空表示对应命令报"未接线"）
 */
typedef struct axk_console_backend {
    axk_state_t    *state;    /**< `state` 命令 */
    axk_param_t    *param;    /**< `param` 命令 */
    axk_slot_t     *slot;     /**< `slot` 命令 */
    axk_diag_ctx_t *diag;     /**< `diag` 命令 */
    axk_link_t     *link;     /**< `link` 命令 */
    axk_console_now_fn now_ms;/**< 可为空：diag uptime 取此时刻，空则按 0 算 */
    void           *now_ctx;  /**< now_ms 的上下文 */
} axk_console_backend_t;

/**
 * @brief 统计快照
 */
typedef struct axk_console_status {
    uint32_t lines;           /**< 执行过的非空命令行数 */
    uint32_t errors;          /**< 未知命令/参数错误/处理失败/超长行次数 */
    uint32_t write_errors;    /**< 输出回调返回非 OK 的次数 */
    uint32_t truncated_lines; /**< 因超过 AXK_CONSOLE_LINE_MAX 被整行丢弃的输入行数 */
} axk_console_status_t;

/**
 * @brief 自定义命令条目
 */
typedef struct axk_console_cmd {
    char               name[AXK_CONSOLE_NAME_MAX]; /**< 命令名 */
    axk_console_cmd_fn fn;                         /**< 处理函数，非空 */
    void              *ctx;                        /**< 透传上下文 */
} axk_console_cmd_t;

/**
 * @brief 控制台实例（必须静态分配）
 */
struct axk_console {
    axk_console_write_fn   write;                 /**< 输出回调 */
    void                  *write_ctx;             /**< 输出回调上下文 */
    axk_console_backend_t  be;                    /**< 后端对象指针 */
    char                   line[AXK_CONSOLE_LINE_MAX + 1U]; /**< 当前输入行 + 结尾零 */
    uint32_t               line_len;              /**< 当前行长度 */
    uint8_t                overflow;              /**< 1 = 当前行已超长，丢弃到下一个换行 */
    axk_console_cmd_t      cmds[AXK_CONSOLE_CUSTOM_MAX]; /**< 扩展命令 */
    uint32_t               cmd_cnt;               /**< 已注册扩展命令数 */
    uint32_t               lines;                 /**< 统计 */
    uint32_t               errors;                /**< 统计 */
    uint32_t               write_errors;          /**< 统计 */
    uint32_t               truncated_lines;       /**< 统计 */
    uint8_t                initialized;           /**< 1 = 已初始化 */
};

/**
 * @brief 初始化控制台
 *
 * @param[out] c         实例，不可为空
 * @param[in]  write     输出回调，不可为空（非阻塞）
 * @param[in]  write_ctx 输出回调上下文，可为空
 * @param[in]  be        后端对象指针，可为空（全为未接线）
 * @return     int32_t   AXK_OK 成功；AXK_ERROR 参数非法
 */
int32_t axk_console_init(axk_console_t *c, axk_console_write_fn write, void *write_ctx,
                         const axk_console_backend_t *be);

/**
 * @brief 注册一个扩展命令（名字不得与内建/已注册命令重复）
 *
 * @param[in,out] c    实例，不可为空且已初始化
 * @param[in]     name 命令名，1..11 字节，不可为空
 * @param[in]     fn   处理函数，不可为空
 * @param[in]     ctx  透传上下文，可为空
 * @return        int32_t AXK_OK 成功；AXK_ERROR 参数非法/重名/表满
 */
int32_t axk_console_register(axk_console_t *c, const char *name, axk_console_cmd_fn fn, void *ctx);

/**
 * @brief 喂入输入字节（可任意分片；遇到 '\n' 才执行一行，'\r' 被忽略）
 *
 * @param[in,out] c    实例，不可为空且已初始化
 * @param[in]     data 输入字节；len > 0 时不可为空
 * @param[in]     len  字节数（可为 0）
 * @return        int32_t AXK_OK 成功（命令处理失败只计数，不影响本函数的 OK）；
 *                       AXK_ERROR 参数非法
 * @note 一行超过 AXK_CONSOLE_LINE_MAX 时整行丢弃并输出 `error: line too long\n`；
 *       换行前未完成的半行留在实例里等下一次 feed（末尾无换行的输入不会执行）。
 */
int32_t axk_console_feed(axk_console_t *c, const uint8_t *data, uint32_t len);

/**
 * @brief 输出一段文本（供命令处理函数/消费仓使用）
 *
 * @param[in,out] c    实例，不可为空且已初始化
 * @param[in]     text 文本；len > 0 时不可为空
 * @param[in]     len  字节数（可为 0）
 * @return        int32_t AXK_OK 成功；AXK_ERROR 参数非法或输出回调失败（write_errors++）
 */
int32_t axk_console_write(axk_console_t *c, const char *text, uint32_t len);

/**
 * @brief 读统计
 *
 * @param[in]  c   实例，不可为空且已初始化
 * @param[out] out 统计输出，不可为空
 * @return     int32_t AXK_OK 成功；AXK_ERROR 参数非法
 */
int32_t axk_console_status(const axk_console_t *c, axk_console_status_t *out);

#endif /* AXK_CONSOLE_H */
