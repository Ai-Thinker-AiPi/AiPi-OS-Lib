/**
 * @file    axk_abi.h
 * @brief   ABI 守卫：核心库与平台/产品编译参数不一致时，在启动第一秒就失败
 * @author  Ai-Thinker AiPi 团队
 * @date    2026-12-08
 *
 * 背景：核心以 `.a` 交付，平台源码与产品代码在另一个工程里编译。两边的
 * `-fshort-enums`、`AXK_*_OPQ`、容量上限只要有一处不同，结构体布局就错位，
 * 表现是随机崩溃而不是编译错误。
 *
 * 用法（产品启动第一件事）：
 * @code
 *   if (axk_sys_abi_tag() != AXK_ABI_TAG) {
 *       LOG_E("axk ABI mismatch: core=%08x local=%08x", axk_sys_abi_tag(), AXK_ABI_TAG);
 *       for (;;) { }
 *   }
 * @endcode
 *
 * 铁律：公式与组成项一旦发布不得修改；要改必须同时发核心与平台源码的新版本，
 *       并写进 CHANGELOG。
 */
#ifndef AXK_ABI_H
#define AXK_ABI_H

#include <stdint.h>

#include <axk_config.h>   /* 端口配置：AXK_*_OPQ、AXK_MAX_*（由 AXK_CONFIG_DIR 提供；尖括号避免命中 axk/common/axk_config.h） */

#include "axk/common/axk_config.h"
#include "axk/execution/axk_cap.h"
#include "axk/execution/axk_prog.h"
#include "axk/execution/axk_vm.h"
#include "axk/kernel/axk_osal.h"

/** @brief 混合函数：把每个组成项打散后再异或 */
#define AXK_ABI_MIX(v) ((uint32_t)((uint32_t)(v) * 2654435761u))

/**
 * @brief 本地 ABI 标记：核心库与产品侧用同一个公式计算，必须相等
 *
 * 组成项刻意包含“会因编译参数变化”的量：枚举尺寸（-fshort-enums）、
 * 静态对象尺寸（AXK_*_OPQ）、结构体尺寸（axk_prog_t / axk_vm_t / axk_cap_reg_t）
 * 与容量上限（AXK_MAX_*）。
 */
#define AXK_ABI_TAG                                                             \
    ((uint32_t)(0x1A2B3C4Du                                                     \
                ^ AXK_ABI_MIX(sizeof(axk_mutex_t))                              \
                ^ AXK_ABI_MIX(sizeof(axk_sem_t))                                \
                ^ AXK_ABI_MIX(sizeof(axk_queue_t))                              \
                ^ AXK_ABI_MIX(sizeof(axk_timer_t))                              \
                ^ AXK_ABI_MIX(sizeof(axk_prog_t))                               \
                ^ AXK_ABI_MIX(sizeof(axk_vm_t))                                 \
                ^ AXK_ABI_MIX(sizeof(axk_cap_reg_t))                            \
                ^ AXK_ABI_MIX(sizeof(axk_diag_t))                               \
                ^ AXK_ABI_MIX(sizeof(axk_prio_t))                               \
                ^ AXK_ABI_MIX(AXK_PROG_VERSION)                                 \
                ^ AXK_ABI_MIX(AXK_IR_MAX)                                       \
                ^ AXK_ABI_MIX(AXK_STACK_MAX)                                    \
                ^ AXK_ABI_MIX(AXK_VAR_MAX)                                      \
                ^ AXK_ABI_MIX(AXK_PROG_CAP_MAX)                                 \
                ^ AXK_ABI_MIX(AXK_DESC_MAX)                                     \
                ^ AXK_ABI_MIX(AXK_CAP_NAME_LEN)                                 \
                ^ AXK_ABI_MIX(AXK_MUTEX_OPQ)                                    \
                ^ AXK_ABI_MIX(AXK_SEM_OPQ)                                      \
                ^ AXK_ABI_MIX(AXK_QUEUE_OPQ)                                    \
                ^ AXK_ABI_MIX(AXK_TIMER_OPQ)                                    \
                ^ AXK_ABI_MIX(AXK_MAX_TASKS)                                    \
                ^ AXK_ABI_MIX(AXK_MAX_QUEUES)                                   \
                ^ AXK_ABI_MIX(AXK_MAX_TIMERS)                                   \
                ^ AXK_ABI_MIX(AXK_QUEUE_ITEM_MAX)))

/**
 * @brief 取核心库编译时的 ABI 标记
 *
 * @return uint32_t 核心库标记；与 AXK_ABI_TAG 不等即判为不兼容
 */
uint32_t axk_sys_abi_tag(void);

/**
 * @brief 取核心库版本字符串（与 axk_config.h 的 AXK_VERSION_STRING 一致）
 *
 * @return const char * 不以空结尾以外的任何格式约定，仅用于日志
 */
const char *axk_sys_version(void);

#endif /* AXK_ABI_H */
