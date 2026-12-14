/**
 * @file    axk_port.h
 * @brief   平台契约：任何一颗芯片只要实现这张表，就能跑 AiPi-OS 内核
 * @author  Ai-Thinker AiPi 团队
 * @date    2026-12-03
 *
 * 铁律：src/components 与 src/core 下的代码只允许 include <axk/...>（其中平台契约在 axk/platform/），
 *       禁止出现任何芯片 SDK 头文件（由 tools/check_boundary.py 在 CI 中强制）。
 */
#ifndef AXK_PORT_H
#define AXK_PORT_H

#include <stdint.h>

#include "axk/common/axk_errcode.h"

/**
 * @brief 日志级别
 */
typedef enum axk_log_level {
    AXK_LOG_ERROR = 0,      /**< 错误 */
    AXK_LOG_WARN  = 1,      /**< 告警 */
    AXK_LOG_INFO  = 2,      /**< 信息 */
    AXK_LOG_DBG   = 3       /**< 调试 */
} axk_log_level_t;

/**
 * @brief 逻辑通道编号：与硬件 UART 的对应关系由平台决定
 */
typedef enum axk_chan_id {
    AXK_CHAN_HOST   = 0,    /**< 上位机通道（USB-CDC / UART / WiFi 由平台决定；数据格式见 axk/comm/axk_link.h） */
    AXK_CHAN_PLUGIN = 1,    /**< 插件总线（真机走 UART） */
    AXK_CHAN_LOG    = 2     /**< 调试日志口 */
} axk_chan_id_t;

/**
 * @brief 平台契约表：时钟、日志、串口、Flash、复位
 *
 * 长度语义（三个 port 必须一致，S 契约"换平台行为不变"）：
 *   - `len == 0` 不是错误：`chan_send` / `chan_recv` 返回 0，`flash_read` /
 *     `flash_write` / `flash_erase` 返回 `AXK_OK`，且不得解引用缓冲指针；
 *   - `len > 0` 时缓冲指针不可为空，否则一律 `AXK_ERROR`；
 *   - 移位/长度类参数一律按无符号处理，越界检查使用减法形式避免回绕。
 */
typedef struct axk_port {
    /** @brief 单调时钟，单位微秒 */
    uint64_t (*now_us)(void);

    /**
     * @brief 打印一行日志（printf 语义）
     * @note  格式化与输出都由端口完成（vsnprintf/vprintf/UART/ITM 各随本机），
     *        内核不做任何字符串格式化，也不持有日志缓冲；实现方负责换行。
     */
    void     (*log_printf)(axk_log_level_t level, const char *fmt, ...);

    /** @brief 打开通道，baud 对虚拟通道可忽略 */
    int32_t  (*chan_open)(uint8_t chan, uint32_t baud);

    /** @brief 发送字节 */
    int32_t  (*chan_send)(uint8_t chan, const uint8_t *buf, uint16_t len);

    /** @brief 接收字节，非阻塞，返回实际字节数 */
    int32_t  (*chan_recv)(uint8_t chan, uint8_t *buf, uint16_t len);

    /** @brief 读 Flash */
    int32_t  (*flash_read)(uint32_t addr, void *buf, uint32_t len);

    /** @brief 写 Flash */
    int32_t  (*flash_write)(uint32_t addr, const void *buf, uint32_t len);

    /** @brief 擦除 Flash */
    int32_t  (*flash_erase)(uint32_t addr, uint32_t len);

    /** @brief 软复位 */
    void     (*reset)(void);
} axk_port_t;

/** @brief 全局平台表，由具体芯片实现提供 */
extern const axk_port_t *g_axk_port;

#endif /* AXK_PORT_H */
