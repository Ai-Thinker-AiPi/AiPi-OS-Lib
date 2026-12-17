/**
 * @file    axk_diag.h
 * @brief   诊断与看门狗：心跳、自检汇总、故障计数
 * @author  Ai-Thinker AiPi 团队
 * @date    2026-12-11
 *
 * 定位：**纯逻辑，不建任务、不碰 OSAL**。产品侧按定稿 §5.2 的 T5（IDLE 优先级、1 s 周期）
 *       调 `axk_diag_beat()` 与 `axk_diag_tick()`；这样主机上可用虚拟时钟把边界测透。
 *
 * 三件事：
 *   1. **心跳**：主循环每次转一圈喂一次；间隔超过 1.5 个周期即记一次 `misses`；
 *   2. **自检**：注册若干周期检查（如栈余量、Flash 可读、传输层错误率），到期执行并汇总；
 *   3. **故障计数**：其它模块用 `axk_diag_note_fault()` 上报，快照里给出总数与最近一次诊断码。
 *
 * 口径：所有计数只增不减（回绕后按差值用）；不动态分配；单实例可重入初始化。
 */
#ifndef AXK_DIAG_H
#define AXK_DIAG_H

#include <stdint.h>

#include "axk/common/axk_config.h"
#include "axk/common/axk_errcode.h"

/** @brief 可登记的自检项上限 */
#define AXK_DIAG_MAX_CHECKS     4U

/** @brief 名称长度（含结尾零），仅用于日志与快照 */
#define AXK_DIAG_NAME_LEN       16U

/**
 * @brief 自检回调
 *
 * @param[out] code 失败时写入诊断码，可为空
 * @return     int32_t AXK_OK 通过；AXK_ERROR 失败
 */
typedef int32_t (*axk_diag_check_fn)(axk_diag_t *code);

/**
 * @brief 一个自检项
 */
typedef struct axk_diag_check {
    char             name[AXK_DIAG_NAME_LEN]; /**< 名称 */
    axk_diag_check_fn fn;                     /**< 回调；非空表示已登记 */
    uint32_t         period_ms;               /**< 执行周期，>= 1 */
    uint32_t         next_ms;                 /**< 下次到期时刻（绝对） */
    uint32_t         runs;                    /**< 已执行次数 */
    uint32_t         fails;                   /**< 失败次数 */
    axk_diag_t       last_code;               /**< 最近一次失败的诊断码 */
} axk_diag_check_t;

/**
 * @brief 诊断实例
 */
typedef struct axk_diag_ctx {
    uint32_t        beat_ms;        /**< 心跳周期（毫秒） */
    uint32_t        last_beat_ms;   /**< 上次心跳时刻 */
    uint32_t        started_ms;     /**< 初始化时刻（算 uptime） */
    uint32_t        heartbeats;     /**< 心跳次数 */
    uint32_t        misses;         /**< 心跳超期次数 */
    axk_diag_check_t checks[AXK_DIAG_MAX_CHECKS]; /**< 自检表 */
    uint32_t        check_cnt;      /**< 已登记条数 */
    uint32_t        faults;         /**< 外部上报的故障总数 */
    axk_diag_t      last_fault;     /**< 最近一次故障诊断码 */
    uint8_t         initialized;    /**< 1 表示已初始化 */
} axk_diag_ctx_t;

/**
 * @brief 对外快照（给日志、协议或上位机读）
 */
typedef struct axk_diag_status {
    uint32_t   uptime_ms;       /**< 自初始化以来的毫秒数 */
    uint32_t   heartbeats;      /**< 心跳次数 */
    uint32_t   misses;          /**< 心跳超期次数 */
    uint32_t   check_runs;      /**< 自检总执行次数（所有项之和） */
    uint32_t   check_fails;     /**< 自检总失败次数 */
    uint32_t   faults;          /**< 外部上报故障总数 */
    axk_diag_t last_fault;      /**< 最近故障码；无故障为 AXK_DIAG_NONE */
    uint8_t    healthy;         /**< 1 表示当前无未恢复故障（见 §判据） */
} axk_diag_status_t;

/**
 * @brief 初始化诊断实例
 *
 * @param[out] d       实例，不可为空
 * @param[in]  beat_ms 心跳周期（毫秒），必须 >= 1
 * @param[in]  now_ms  当前时刻（毫秒，单调）
 * @return     int32_t AXK_OK 成功；AXK_ERROR 参数非法
 */
int32_t axk_diag_init(axk_diag_ctx_t *d, uint32_t beat_ms, uint32_t now_ms);

/**
 * @brief 喂一次心跳
 *
 * @param[in,out] d      实例，不可为空
 * @param[in]     now_ms 当前时刻
 * @return        int32_t AXK_OK 成功；AXK_ERROR 未初始化
 * @note 间隔 > 1.5×beat_ms 记一次 `misses`（只记一次，不按倍数累加）；
 *       回绕用有符号差值判断。产品侧主循环每转一圈调一次。
 */
int32_t axk_diag_beat(axk_diag_ctx_t *d, uint32_t now_ms);

/**
 * @brief 登记一个周期自检项
 *
 * @param[in,out] d         实例，不可为空
 * @param[in]     name      名称（≤15 字节），可为空
 * @param[in]     fn        回调，不可为空
 * @param[in]     period_ms 周期（毫秒），必须 >= 1
 * @param[in]     now_ms    当前时刻（首次到期 = now + period）
 * @return        int32_t   AXK_OK 成功；AXK_ERROR 参数非法或表已满
 */
int32_t axk_diag_check_add(axk_diag_ctx_t *d, const char *name, axk_diag_check_fn fn,
                           uint32_t period_ms, uint32_t now_ms);

/**
 * @brief 推进一次：执行所有到期自检
 *
 * @param[in,out] d      实例，不可为空
 * @param[in]     now_ms 当前时刻
 * @return        int32_t AXK_OK 成功；AXK_ERROR 未初始化
 * @note 单个自检失败只计数并记诊断码，不影响其它项；落后超过一个周期只补跑一次。
 */
int32_t axk_diag_tick(axk_diag_ctx_t *d, uint32_t now_ms);

/**
 * @brief 外部上报一次故障（供传输层/调度器/VM 调用）
 *
 * @param[in,out] d    实例，不可为空
 * @param[in]     code 诊断码（AXK_DIAG_NONE 表示"恢复"，不计入故障数）
 * @return        int32_t AXK_OK 成功；AXK_ERROR 参数非法
 * @note `AXK_DIAG_NONE` 用于清除 `last_fault`（恢复上报），`faults` 不增加。
 */
int32_t axk_diag_note_fault(axk_diag_ctx_t *d, axk_diag_t code);

/**
 * @brief 读快照
 *
 * @param[in]  d   实例，不可为空
 * @param[out] out 快照，不可为空
 * @return     int32_t AXK_OK 成功；AXK_ERROR 参数非法
 * @note `healthy == 1` 的判据：`last_fault == NONE` 且 `misses == 0`（自检失败不清 healthy，
 *       因为自检项代表"曾经发现过问题"，由调用方按 `check_fails` 自行决策）。
 */
int32_t axk_diag_status(const axk_diag_ctx_t *d, uint32_t now_ms, axk_diag_status_t *out);

#endif /* AXK_DIAG_H */
