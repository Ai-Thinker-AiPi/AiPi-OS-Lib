/**
 * @file    axk_sched.h
 * @brief   程序调度：按绝对时间节拍驱动多个字节码程序（T1 执行引擎的纯逻辑部分）
 * @author  Ai-Thinker AiPi 团队
 * @date    2026-12-11
 *
 * 定位：调度**不建任务、不碰 OSAL**。产品侧 T1 任务按"下一个截止时刻"睡眠，
 *       醒来调 `axk_sched_tick(now_ms)`；这样同一套逻辑在主机上可用虚拟时钟测透。
 *
 * 口径（定稿 §5.2 / §6.1）：
 *   - 绝对时间推进：`next += period`，不累积漂移；
 *   - **不补跑**：落后超过一个周期时丢弃欠账（`next = now + period`），避免一次醒来跑多遍；
 *   - 单程序失败不拖累他人：故障只计数并记录诊断码；
 *   - 全部静态定长，无动态分配；
 *   - v4（AXK_RUNFILE_VER_RULE）：变量跨周期保留；WAIT 让出本次 tick、到期从下一条恢复；
 *     事件触发按 (plugin_id, cap_id, channel) 匹配，单槽一个 pending 位，合并计数不排队积压；
 *     同 tick 内每个槽最多派发一次；触发可在周期之外立即唤醒（下一次 tick 即执行）；
 *     故障后保留变量、复位到 pc=0，在下一次周期/触发时重试（不补跑）。
 */
#ifndef AXK_SCHED_H
#define AXK_SCHED_H

#include <stdint.h>

#include "axk/common/axk_config.h"
#include "axk/common/axk_errcode.h"
#include "axk/execution/axk_prog.h"
#include "axk/execution/axk_vm.h"

/** @brief 可同时调度的程序数上限 */
#define AXK_SCHED_MAX_PROGS     4U

/**
 * @brief 一个调度槽
 */
typedef struct axk_sched_slot {
    const axk_prog_t *prog;         /**< 程序（运行文件解码产物），非空表示占用 */
    axk_vm_t          vm;           /**< 该程序的 VM 实例 */
    uint32_t          period_ms;    /**< 周期；v2/v3 必须 >=1，v4 事件型可为 0（加触发表） */
    uint32_t          next_ms;      /**< 下次到期时刻（绝对，与 tick 的 now_ms 同基准） */
    uint32_t          runs;         /**< 已派发次数（含 v4 WAIT 恢复） */
    uint32_t          faults;       /**< 失败次数 */
    axk_diag_t        last_diag;    /**< 最近一次失败的诊断码 */
    uint32_t          waits;        /**< v4 进入 WAIT 挂起的次数 */
    uint32_t          pending_ms;   /**< v4 事件触发待处理的时刻 */
    uint8_t           pending;      /**< v4 事件触发待处理标志（单槽合并，不排队） */
} axk_sched_slot_t;

/**
 * @brief 调度器实例
 */
typedef struct axk_sched {
    axk_sched_slot_t slots[AXK_SCHED_MAX_PROGS];  /**< 槽位表 */
    uint32_t         count;         /**< 已登记程序数 */
    uint32_t         ticks;         /**< tick 调用次数 */
    uint32_t         lates;         /**< 检测到"落后超过一个周期"的次数 */
    uint32_t         triggers;      /**< axk_sched_trigger 调用次数 */
    uint32_t         trig_matched;  /**< 触发命中槽位次数（含被合并的） */
    uint32_t         trig_merged;   /**< 触发到达时该槽已有 pending 而被合并的次数 */
} axk_sched_t;

/**
 * @brief 初始化调度器
 *
 * @param[out] s 实例，不可为空
 * @return     int32_t AXK_OK 成功；AXK_ERROR 参数为空
 */
int32_t axk_sched_init(axk_sched_t *s);

/**
 * @brief 登记一个周期程序
 *
 * @param[in,out] s         实例，不可为空
 * @param[in]     prog      程序，不可为空
 * @param[in]     period_ms 周期（毫秒）；v2/v3 必须 >= 1；v4 可为 0（仅事件触发，须有触发表）
 * @param[in]     now_ms    当前时刻，作为首次到期基准
 * @return        int32_t   AXK_OK 成功；AXK_ERROR 参数非法、周期为 0（且非 v4 事件型）、槽位已满
 * @note 周期型首次到期 = `now_ms + period_ms`（登记后先等一个周期再跑）。
 *       事件型（v4 + period_ms=0 + 非空触发表）登记后不自动运行，等待 axk_sched_trigger。
 *       v4 的变量区在登记时清零，此后跨周期/跨触发保留；摘除即清零。
 */
int32_t axk_sched_add(axk_sched_t *s, const axk_prog_t *prog, uint32_t period_ms, uint32_t now_ms);

/**
 * @brief 推进一次：执行所有到期程序
 *
 * @param[in,out] s       实例，不可为空
 * @param[in]     now_ms  当前时刻（毫秒，单调）
 * @param[in]     cap_fn  能力调用出口，可为空（程序若引用能力则会失败）
 * @param[in]     ctx     `cap_fn` 的上下文
 * @return        int32_t AXK_OK；AXK_ERROR 参数为空
 * @note 同一 tick 内一个程序**最多跑一次**。落后超过一个周期时丢弃欠账并计 `lates`。
 */
int32_t axk_sched_tick(axk_sched_t *s, uint32_t now_ms, axk_vm_cap_fn cap_fn, void *ctx);

/**
 * @brief 推进一次：执行所有到期程序（扩展能力回调，带 op/通道绑定）
 *
 * @param[in,out] s       实例，不可为空
 * @param[in]     now_ms  当前时刻（毫秒，单调）
 * @param[in]     cap_fn  扩展能力回调，可为空（程序若引用能力则会失败）
 * @param[in]     ctx     `cap_fn` 的上下文
 * @return        int32_t AXK_OK；AXK_ERROR 参数为空
 * @note 与 axk_sched_tick 相同：同一 tick 内一个程序最多跑一次；失败计入 faults/last_diag。
 */
int32_t axk_sched_tick_ex(axk_sched_t *s, uint32_t now_ms, axk_vm_cap_ex_fn cap_fn, void *ctx);

/**
 * @brief 取下一个到期时刻
 *
 * @param[in]  s 实例，不可为空
 * @param[out] out_ms 下一个到期时刻（毫秒），不可为空
 * @return     int32_t AXK_OK 有已登记程序；AXK_ERROR 参数为空或没有程序
 */
int32_t axk_sched_next_deadline(const axk_sched_t *s, uint32_t *out_ms);

/**
 * @brief 投递一次事件触发（v4）：匹配 (plugin_id, cap_id, channel) 或通配 channel
 *
 * @param[in,out] s         实例，不可为空
 * @param[in]     now_ms    事件时刻（毫秒，与 tick 同基准）
 * @param[in]     plugin_id 插件编号（与事件源一致）
 * @param[in]     cap_id    能力/事件编号
 * @param[in]     channel   来源通道，取值 AXK_CAP_CH_*（产品侧 Power 事件映射为 AXK_CAP_CH_POWER=7）
 * @return        int32_t   AXK_OK 已受理（有无命中都返回 AXK_OK）；AXK_ERROR 参数为空或通道越界
 * @note 边沿语义：每次调用视为一次事件通知；命中槽置 pending（若已有 pending 则合并并计
 *       trig_merged）。引擎不做去抖（由事件源/产品侧负责），无队列积压/溢出。挂起在 WAIT 的槽
 *       也可被置 pending，待本次挂起运行结束后在下一次 tick 以新一次激活（pc=0，变量保留）执行；
 *       同一 tick 每个槽最多执行一次。真正的执行发生在随后以 >= pending_ms 调用 tick 时。
 */
int32_t axk_sched_trigger(axk_sched_t *s, uint32_t now_ms, uint8_t plugin_id, uint8_t cap_id,
                          uint8_t channel);

/**
 * @brief 摘除一个程序（按登记顺序的下标）
 *
 * @param[in,out] s     实例，不可为空
 * @param[in]     index 槽位下标
 * @return        int32_t AXK_OK 成功；AXK_ERROR 参数为空或下标无程序
 * @note 槽位被整体清零（含 v4 跨周期变量、待处理触发与 WAIT 挂起），避免残留状态。
 */
int32_t axk_sched_remove(axk_sched_t *s, uint32_t index);

#endif /* AXK_SCHED_H */
