/**
 * @file    axk_ddcp_event.h
 * @brief   DDCP 插件事件 ring（V1c 契约 §C）：静态定长、满丢最旧 + dropped 计数、无动态内存
 * @author  Ai-Thinker AiPi 团队
 * @date    2026-12-15
 *
 * 定位：把 `axk_ddcp_transport_init()` 的 `on_event(ctx, plugin_id, cap_id, value)` 回调
 * 变成一个"可归集、可计数、可消费"的静态事件流：
 *   - 纯逻辑、不建任务、不碰 OSAL；单生产者（事件在 link 解析回调上下文写，消费在任务里读，
 *     本模块不加锁——若两边在不同任务，由产品仓串行化）；
 *   - 默认容量 32 条 × 4 字节 = 128 字节（+ 计数 ≈ 16 字节，整个实例 144 字节，静态分配）；
 *     可在编译配置里定义 `AXK_DDCP_EVENT_RING_CAP` 覆盖（1..65535；越小越省内存）；
 *   - **满时丢最旧**（环形覆盖）并计 `dropped`，`pushed` 记累计入队；
 *   - 不依赖 DDCP 协议解析、不依赖 transport 结构体（只与 `axk_ddcp_event_fn` 同形），
 *     所以也能被其它事件源复用。
 */
#ifndef AXK_DDCP_EVENT_H
#define AXK_DDCP_EVENT_H

#include <stdint.h>

#include "axk/common/axk_errcode.h"

/** @brief 事件 ring 默认容量（条）；可在编译配置里用同名宏覆盖（1..65535） */
#ifndef AXK_DDCP_EVENT_RING_CAP
#define AXK_DDCP_EVENT_RING_CAP 32U
#endif

/**
 * @brief 一条插件事件（与 `axk_ddcp_event_fn` 的三个摘要字段同形，4 字节）
 */
typedef struct axk_ddcp_event {
    uint8_t  plugin_id;   /**< 插件编号 */
    uint8_t  cap_id;      /**< 能力编号 */
    int16_t  value;       /**< 事件值 */
} axk_ddcp_event_t;

/**
 * @brief 事件 ring 实例（静态定长；必须静态/全局分配）
 */
typedef struct axk_ddcp_event_ring {
    axk_ddcp_event_t items[AXK_DDCP_EVENT_RING_CAP]; /**< 环形条目区 */
    uint32_t         pushed;        /**< 累计入队条数（含被挤掉的） */
    uint32_t         dropped;       /**< 累计因满被丢的最旧条数 */
    uint16_t         head;          /**< 下一个写入位置 */
    uint16_t         count;         /**< 当前条数 */
    uint8_t          initialized;   /**< 1 = 已初始化 */
} axk_ddcp_event_ring_t;

/**
 * @brief 事件 ring 统计快照
 */
typedef struct axk_ddcp_event_ring_stats {
    uint32_t count;      /**< 当前条数 */
    uint32_t capacity;   /**< 容量（AXK_DDCP_EVENT_RING_CAP） */
    uint32_t pushed;     /**< 累计入队条数 */
    uint32_t dropped;    /**< 累计因满被丢的最旧条数 */
} axk_ddcp_event_ring_stats_t;

/**
 * @brief 初始化（清空 ring 与计数）
 *
 * @param[out] ring 实例，不可为空
 * @return     int32_t AXK_OK 成功；AXK_ERROR 参数为空
 */
int32_t axk_ddcp_event_ring_init(axk_ddcp_event_ring_t *ring);

/**
 * @brief 入队一条事件（满时丢最旧并计 dropped；始终成功除非参数非法）
 *
 * @param[in,out] ring      实例，不可为空且已初始化
 * @param[in]     plugin_id 插件编号
 * @param[in]     cap_id    能力编号
 * @param[in]     value     事件值
 * @return        int32_t   AXK_OK 成功；AXK_ERROR 参数为空/未初始化
 */
int32_t axk_ddcp_event_ring_push(axk_ddcp_event_ring_t *ring, uint8_t plugin_id, uint8_t cap_id,
                                 int16_t value);

/**
 * @brief 取一条事件（FIFO，最旧在前）
 *
 * @param[in,out] ring 实例，不可为空且已初始化
 * @param[out]    out  事件输出，不可为空
 * @return        int32_t AXK_OK 取到；AXK_ERROR 空/参数非法
 */
int32_t axk_ddcp_event_ring_pop(axk_ddcp_event_ring_t *ring, axk_ddcp_event_t *out);

/**
 * @brief 批量取事件（FIFO）：最多取 max 条，返回实际取到的条数
 *
 * @param[in,out] ring 实例，不可为空且已初始化
 * @param[out]    out  输出数组；max > 0 时不可为空
 * @param[in]     max  最多取多少条
 * @return        uint32_t 实际取到的条数（0 表示空或参数非法）
 * @note 不阻塞、不回调；可在任务里按需 drain。
 */
uint32_t axk_ddcp_event_ring_drain(axk_ddcp_event_ring_t *ring, axk_ddcp_event_t *out, uint32_t max);

/**
 * @brief 读统计
 *
 * @param[in]  ring 实例，不可为空且已初始化
 * @param[out] out  统计输出，不可为空
 * @return     int32_t AXK_OK 成功；AXK_ERROR 参数非法
 */
int32_t axk_ddcp_event_ring_status(const axk_ddcp_event_ring_t *ring, axk_ddcp_event_ring_stats_t *out);

/**
 * @brief 清空 ring（条目与 pushed/dropped 计数一起归零）
 *
 * @param[in,out] ring 实例，不可为空且已初始化
 * @return        int32_t AXK_OK 成功；AXK_ERROR 参数非法
 */
int32_t axk_ddcp_event_ring_clear(axk_ddcp_event_ring_t *ring);

/**
 * @brief `on_event` 回调适配器：ctx 传 `axk_ddcp_event_ring_t *`，把事件 push 进 ring
 *
 * @param[in] ctx       ring 实例（可为空——为空时静默丢弃）
 * @param[in] plugin_id 插件编号
 * @param[in] cap_id    能力编号
 * @param[in] value     事件值
 * @return              无
 * @note 用法：`axk_ddcp_transport_init(&tp, tx, ctx, axk_ddcp_event_ring_on_event, &ring)`。
 *       回调里做的是 O(1) 写入；ring 满时覆盖最旧条目并 `dropped++`。
 */
void axk_ddcp_event_ring_on_event(void *ctx, uint8_t plugin_id, uint8_t cap_id, int16_t value);

#endif /* AXK_DDCP_EVENT_H */
