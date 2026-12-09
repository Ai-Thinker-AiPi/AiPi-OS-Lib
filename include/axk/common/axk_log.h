/**
 * @file    axk_log.h
 * @brief   分级日志：release 只打启动横幅，debug 打全部运行节点
 * @author  Ai-Thinker AiPi 团队
 * @date    2026-12-09
 *
 * 级别由编译期常量 AXK_LOG_LEVEL 决定（CMake 变量同名）：
 *   0 —— 只打启动横幅（release 默认；运行期日志被编译排除，不占空间）
 *   1 —— +错误   2 —— +告警   3 —— +信息   4 —— +调试（debug 默认，覆盖全部运行节点）
 *
 * 所有输出走 g_axk_port->log_write；g_axk_port 未就绪时静默丢弃，不崩溃。
 */
#ifndef AXK_LOG_H
#define AXK_LOG_H

#include "axk/common/axk_config.h"
#include "axk/platform/axk_port.h"

#ifndef AXK_LOG_LEVEL
#define AXK_LOG_LEVEL 0
#endif

/** @brief 编译期是否打开了运行日志（release 为 0） */
#define AXK_LOG_ENABLED (AXK_LOG_LEVEL > 0)

/**
 * @brief 格式化写一行日志（内部接口，业务代码请用 AXK_LOGx 宏）
 * @param level 日志级别
 * @param fmt   printf 风格格式串
 */
void axk_log_write(axk_log_level_t level, const char *fmt, ...);

/**
 * @brief 打印启动横幅：OS 名称、版本、构建类型、构建时间、ABI 标记
 * @note  任何 AXK_LOG_LEVEL 下都会打印，release 版本只打这一条
 */
void axk_boot_banner(void);

#define AXK_LOGE(...)                                                           \
    do {                                                                        \
        if (AXK_LOG_LEVEL >= 1) { axk_log_write(AXK_LOG_ERROR, __VA_ARGS__); }   \
    } while (0)

#define AXK_LOGW(...)                                                           \
    do {                                                                        \
        if (AXK_LOG_LEVEL >= 2) { axk_log_write(AXK_LOG_WARN, __VA_ARGS__); }    \
    } while (0)

#define AXK_LOGI(...)                                                           \
    do {                                                                        \
        if (AXK_LOG_LEVEL >= 3) { axk_log_write(AXK_LOG_INFO, __VA_ARGS__); }    \
    } while (0)

/** @brief 运行节点日志：release 下被完全编译掉 */
#define AXK_LOGD(...)                                                           \
    do {                                                                        \
        if (AXK_LOG_LEVEL >= 4) { axk_log_write(AXK_LOG_DBG, __VA_ARGS__); }     \
    } while (0)

#endif /* AXK_LOG_H */
