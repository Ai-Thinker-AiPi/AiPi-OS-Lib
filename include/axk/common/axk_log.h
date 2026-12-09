/**
 * @file    axk_log.h
 * @brief   分级日志：release 只打启动横幅，debug 打全部运行节点
 * @author  Ai-Thinker AiPi 团队
 * @date    2026-12-09
 *
 * 级别是**外部构建配置**，不是在 AiPi-OS 里改：构建系统定义 AXK_CONFIG_LOG_LEVEL
 * （AiPi-OS 自己的 CMake 变量 AXK_LOG_LEVEL / 产品仓的编译开关都映射到它）：
 *   0 —— 只打启动横幅（release 默认；运行期日志被编译排除，不占空间）
 *   1 —— +错误   2 —— +告警   3 —— +信息   4 —— +调试（debug 默认，覆盖全部运行节点）
 *
 * 所有输出走 g_axk_port->log_printf：格式化与落地都在端口，内核不内置任何打印实现；
 * g_axk_port 未就绪时静默丢弃，不崩溃。
 */
#ifndef AXK_LOG_H
#define AXK_LOG_H

#include "axk/common/axk_config.h"
#include "axk/platform/axk_port.h"

#ifndef AXK_CONFIG_LOG_LEVEL
#define AXK_CONFIG_LOG_LEVEL 0      /* 外部未配置时按 release 处理 */
#endif

/** @brief 生效的日志级别（只读，改它请改 AXK_CONFIG_LOG_LEVEL） */
#define AXK_LOG_LEVEL AXK_CONFIG_LOG_LEVEL

/** @brief 编译期是否打开了运行日志（release 为 0） */
#define AXK_LOG_ENABLED (AXK_LOG_LEVEL > 0)

/**
 * @brief 打印启动横幅：OS 名称、版本、构建类型、构建时间、ABI 标记
 * @note  任何 AXK_LOG_LEVEL 下都会打印，release 版本只打这一条
 */
void axk_boot_banner(void);

/*
 * 级别不足时宏展开为空：不仅省代码，也不引入 g_axk_port 符号引用，
 * 这样 release 版内核可独立链接（测试/仿真无需平台表）。
 * 级别够时直接调端口变参接口——格式化与落地都在端口，内核不做格式化。
 */
#define AXK_LOG_AT(level_const, threshold, ...)                                     \
    do {                                                                            \
        if ((AXK_LOG_LEVEL >= (threshold)) && (g_axk_port != NULL) &&                \
            (g_axk_port->log_printf != NULL)) {                                      \
            g_axk_port->log_printf((level_const), __VA_ARGS__);                      \
        }                                                                            \
    } while (0)

#if AXK_LOG_LEVEL >= 1
#define AXK_LOGE(...)   AXK_LOG_AT(AXK_LOG_ERROR, 1, __VA_ARGS__)
#else
#define AXK_LOGE(...)   do { } while (0)
#endif

#if AXK_LOG_LEVEL >= 2
#define AXK_LOGW(...)   AXK_LOG_AT(AXK_LOG_WARN, 2, __VA_ARGS__)
#else
#define AXK_LOGW(...)   do { } while (0)
#endif

#if AXK_LOG_LEVEL >= 3
#define AXK_LOGI(...)   AXK_LOG_AT(AXK_LOG_INFO, 3, __VA_ARGS__)
#else
#define AXK_LOGI(...)   do { } while (0)
#endif

#if AXK_LOG_LEVEL >= 4
#define AXK_LOGD(...)   AXK_LOG_AT(AXK_LOG_DBG, 4, __VA_ARGS__)
#else
#define AXK_LOGD(...)   do { } while (0)
#endif

#endif /* AXK_LOG_H */
