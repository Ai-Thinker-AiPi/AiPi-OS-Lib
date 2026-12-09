/**
 * @file    axk_event.h
 * @brief   事件集：32 位标志位的设置、清除与等待
 * @author  Ai-Thinker AiPi 团队
 * @date    2026-12-06
 */
#ifndef AXK_EVENT_H
#define AXK_EVENT_H

#include <stdint.h>

#include "axk/common/axk_errcode.h"

/** @brief 等待任意一位命中 */
#define AXK_EVENT_WAIT_ANY  0U

/** @brief 等待全部位命中 */
#define AXK_EVENT_WAIT_ALL  1U

/** @brief 事件集对象 */
typedef struct axk_event {
    volatile uint32_t flags;    /**< 当前标志位 */
} axk_event_t;

/**
 * @brief 初始化事件集
 *
 * @param[in,out] event 事件集对象，不可为空
 * @return        int32_t AXK_OK 表示成功
 */
int32_t axk_event_init(axk_event_t *event);

/**
 * @brief 置位若干标志（当前实现依赖临界区，不可在中断中调用）
 *
 * @param[in,out] event 事件集对象，不可为空
 * @param[in]     mask  要置位的掩码
 * @return        int32_t AXK_OK 表示成功
 */
int32_t axk_event_set(axk_event_t *event, uint32_t mask);

/**
 * @brief 清除若干标志
 *
 * @param[in,out] event 事件集对象，不可为空
 * @param[in]     mask  要清除的掩码
 * @return        int32_t AXK_OK 表示成功
 */
int32_t axk_event_clear(axk_event_t *event, uint32_t mask);

/**
 * @brief 读取当前标志位，不清除
 *
 * @param[in] event 事件集对象，不可为空
 * @return    uint32_t 当前标志位，参数为空返回 0
 */
uint32_t axk_event_peek(const axk_event_t *event);

/**
 * @brief 等待标志位命中
 *
 * @param[in,out] event 事件集对象，不可为空
 * @param[in]     mask  关注的掩码
 * @param[in]     mode  AXK_EVENT_WAIT_ANY 或 AXK_EVENT_WAIT_ALL
 * @param[in]     to_ms 超时毫秒，0 表示不等待
 * @param[out]    hit   命中的标志位，可为空
 * @return        int32_t 等待结果
 *              - AXK_OK: 已命中
 *              - AXK_TIMEOUT: 超时仍未命中
 *              - AXK_ERROR: 参数非法
 * @note  等待期间按 OSAL 的时间接口轮询，不占用 CPU 空转
 */
int32_t axk_event_wait(axk_event_t *event, uint32_t mask, uint8_t mode, uint32_t to_ms, uint32_t *hit);

#endif /* AXK_EVENT_H */
