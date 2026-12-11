/**
 * @file    axk_errcode.h
 * @brief   统一返回码与诊断码
 * @author  Ai-Thinker AiPi 团队
 * @date    2026-12-03
 */
#ifndef AXK_ERRCODE_H
#define AXK_ERRCODE_H

#include <stdint.h>

/** @brief 统一成功返回码 */
#define AXK_OK          0

/** @brief 统一失败返回码 */
#define AXK_ERROR       (-1)

/** @brief 超时返回码 */
#define AXK_TIMEOUT     (-2)

/**
 * @brief 诊断码：失败语义的唯一出口，对应技术定稿 §9
 */
typedef enum axk_diag {
    AXK_DIAG_NONE = 0,          /**< 无故障 */
    AXK_DIAG_IR_INVALID,        /**< 运行文件非法：版本/条数/操作码/跳转目标越界 */
    AXK_DIAG_CAP_MISSING,       /**< 能力不在注册表 */
    AXK_DIAG_CAP_FAIL,          /**< 能力调用失败或插件无响应 */
    AXK_DIAG_VM_FAULT           /**< VM 故障：栈溢出、变量越界、PC 越界 */
} axk_diag_t;

#endif /* AXK_ERRCODE_H */
