/**
 * @file    axk_mailbox.h
 * @brief   邮箱：单槽覆盖式消息传递，用于短报文交接
 * @author  Ai-Thinker AiPi 团队
 * @date    2026-12-06
 */
#ifndef AXK_MAILBOX_H
#define AXK_MAILBOX_H

#include <stdint.h>

#include "axk/common/axk_errcode.h"

/** @brief 邮箱单条消息的最大字节数 */
#define AXK_MAILBOX_BYTES   32U

/** @brief 邮箱对象：只保留最新一条消息 */
typedef struct axk_mailbox {
    uint8_t  slot[AXK_MAILBOX_BYTES];   /**< 消息内容 */
    uint16_t len;                       /**< 消息长度 */
    uint8_t  full;                      /**< 1 表示槽内有未取消息 */
    uint8_t  seq;                       /**< 投递序号，可判断是否被覆盖 */
} axk_mailbox_t;

/**
 * @brief 初始化邮箱
 *
 * @param[in,out] box 邮箱对象，不可为空
 * @return        int32_t AXK_OK 表示成功
 */
int32_t axk_mailbox_init(axk_mailbox_t *box);

/**
 * @brief 投递消息，槽内已有消息时覆盖
 *
 * @param[in,out] box  邮箱对象，不可为空
 * @param[in]     data 消息内容，不可为空
 * @param[in]     len  消息长度，1..AXK_MAILBOX_BYTES
 * @return        int32_t AXK_OK 表示成功，参数非法返回 AXK_ERROR
 */
int32_t axk_mailbox_post(axk_mailbox_t *box, const void *data, uint16_t len);

/**
 * @brief 取走消息，取走后槽位清空
 *
 * @param[in,out] box   邮箱对象，不可为空
 * @param[out]    out   接收缓冲，不可为空
 * @param[in]     cap   接收缓冲容量
 * @param[out]    len   实际长度，可为空
 * @return        int32_t 取件结果
 *              - AXK_OK: 取到
 *              - AXK_ERROR: 参数非法或槽内为空
 */
int32_t axk_mailbox_fetch(axk_mailbox_t *box, void *out, uint16_t cap, uint16_t *len);

/**
 * @brief 查询是否有待取消息
 *
 * @param[in] box 邮箱对象，不可为空
 * @return    uint8_t 1 表示有待取消息，0 表示空
 */
uint8_t axk_mailbox_pending(const axk_mailbox_t *box);

#endif /* AXK_MAILBOX_H */
