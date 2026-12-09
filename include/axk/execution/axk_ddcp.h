/**
 * @file    axk_ddcp.h
 * @brief   DDCP（设备描述上下文协议）帧格式与报文类型
 *
 * 协议用途：设备（插件）向中枢描述自身能力，中枢据此建立能力注册表并下发调用。
 * 与 MCP（模型上下文协议）无关，二者不可混用缩写。
 * @author  Ai-Thinker AiPi 团队
 * @date    2026-12-03
 *
 * 帧：SOF | type | len | payload | crc | EOF
 */
#ifndef AXK_DDCP_H
#define AXK_DDCP_H

#include <stdint.h>

/** @brief 帧起始字节 */
#define AXK_DDCP_SOF             0x7E

/** @brief 帧结束字节 */
#define AXK_DDCP_EOF             0x7F

/** @brief 单帧负载上限（字节） */
#define AXK_DDCP_PAYLOAD_MAX     256

/**
 * @brief 报文类型：八类
 */
typedef enum axk_ddcp_type {
    AXK_DDCP_DISCOVER    = 0x01,     /**< 枚举插件 */
    AXK_DDCP_DESCRIBE    = 0x02,     /**< 取插件自描述 */
    AXK_DDCP_INVOKE      = 0x03,     /**< 调用能力 */
    AXK_DDCP_RESULT      = 0x04,     /**< 调用结果 */
    AXK_DDCP_EVENT       = 0x05,     /**< 插件事件上报 */
    AXK_DDCP_READ        = 0x06,     /**< 读感知能力 */
    AXK_DDCP_SELF_TEST   = 0x07,     /**< 自检 */
    AXK_DDCP_HEARTBEAT   = 0x08      /**< 心跳 */
} axk_ddcp_type_t;

/**
 * @brief 帧头：与负载、CRC 一起构成完整帧
 */
typedef struct axk_ddcp_frame {
    uint8_t     sof;                        /**< 固定 AXK_DDCP_SOF */
    uint8_t     type;                       /**< 报文类型，见 axk_ddcp_type */
    uint16_t    len;                        /**< 负载长度，不超 AXK_DDCP_PAYLOAD_MAX */
    uint8_t     payload[AXK_DDCP_PAYLOAD_MAX]; /**< 负载 */
    uint16_t    crc;                        /**< 负载与类型字段的 CRC16 */
    uint8_t     eof;                        /**< 固定 AXK_DDCP_EOF */
} axk_ddcp_frame_t;

#endif /* AXK_DDCP_H */
