/**
 * @file    axk_vm.h
 * @brief   字节码虚拟机：指令集与执行上下文
 * @author  Ai-Thinker AiPi 团队
 * @date    2026-12-03
 *
 * 口径：10 个操作码的栈机（含通用比较 CMP），栈/变量/指令全部静态定长，无 malloc。
 */
#ifndef AXK_VM_H
#define AXK_VM_H

#include <stdint.h>

#include "axk/common/axk_config.h"
#include "axk/common/axk_errcode.h"
#include "axk/execution/axk_prog.h"

/**
 * @brief 操作码（10 个，数量与枚举自证）
 */
typedef enum axk_opcode {
    AXK_OP_HALT     = 0x00,     /**< 程序结束 */
    AXK_OP_LOAD     = 0x01,     /**< 常量入栈，arg 为常量 */
    AXK_OP_READ     = 0x02,     /**< 读感知能力，结果入栈，a 为能力引用下标 */
    AXK_OP_COMPUTE  = 0x03,     /**< 调本地算法能力，弹参压结果，a 为能力引用下标 */
    AXK_OP_CALL     = 0x04,     /**< 调执行能力，消费栈参，a 为能力引用下标 */
    AXK_OP_STORE    = 0x05,     /**< 栈顶写入变量，a 为变量下标 */
    AXK_OP_LOADVAR  = 0x06,     /**< 变量入栈，a 为变量下标 */
    AXK_OP_JMP      = 0x07,     /**< 无条件跳转，arg 为绝对指令下标 */
    AXK_OP_JZT      = 0x08,     /**< 栈顶为 0 则跳转，arg 为绝对指令下标 */
    AXK_OP_CMP      = 0x09,     /**< 通用比较：弹 rhs/lhs，压 0/1，arg 为 axk_cmp_mode_t */
    AXK_OP_LIMIT    = 0x0A      /**< 操作码上界，非合法指令 */
} axk_opcode_t;

/**
 * @brief AXK_OP_CMP 的比较方式（存放在 instr.arg）
 */
typedef enum axk_cmp_mode {
    AXK_CMP_EQ      = 0,        /**< lhs == rhs */
    AXK_CMP_NE      = 1,        /**< lhs != rhs */
    AXK_CMP_LT      = 2,        /**< lhs < rhs（有符号） */
    AXK_CMP_LE      = 3,        /**< lhs <= rhs（有符号） */
    AXK_CMP_GT      = 4,        /**< lhs > rhs（有符号） */
    AXK_CMP_GE      = 5,        /**< lhs >= rhs（有符号） */
    AXK_CMP_LIMIT   = 6         /**< 比较方式上界，非合法值 */
} axk_cmp_mode_t;

/**
 * @brief 虚拟机执行上下文
 */
typedef struct axk_vm {
    const axk_prog_t *prog;                     /**< 当前程序，执行期间不可变 */
    int16_t           stack[AXK_STACK_MAX];     /**< 求值栈 */
    uint16_t          sp;                       /**< 栈顶下标，指向下一个空位 */
    uint16_t          pc;                       /**< 当前指令下标 */
    int16_t           var[AXK_VAR_MAX];         /**< 变量区 */
} axk_vm_t;

/**
 * @brief 能力调用回调：由运行时或仿真器注入，VM 自身不关心能力来自哪里
 *
 * @param[in]  ctx       调用方上下文
 * @param[in]  plugin_id 插件编号
 * @param[in]  cap_id    能力编号
 * @param[in]  in        入参
 * @param[out] out       出参，不可为空
 * @return     int32_t   AXK_OK 表示成功，其它值表示能力调用失败
 */
typedef int32_t (*axk_vm_cap_fn)(void *ctx, uint8_t plugin_id, uint8_t cap_id, int16_t in, int16_t *out);

/**
 * @brief 初始化虚拟机上下文
 *
 * @param[out] vm     待初始化的上下文，不可为空
 * @param[in]  prog   程序，不可为空，生命周期必须长于 vm
 * @return     int32_t 初始化结果
 *              - AXK_OK: 成功
 *              - AXK_ERROR: 参数为空
 * @note  只清栈与 pc，不校验程序；校验由 axk_prog_validate 负责
 */
int32_t axk_vm_init(axk_vm_t *vm, const axk_prog_t *prog);

/**
 * @brief 单步执行一条指令
 *
 * @param[in,out] vm      虚拟机上下文，不可为空
 * @param[in]     cap_fn  能力调用回调，可为空；为空时遇到能力指令判为能力缺失
 * @param[in]     ctx     透传给 cap_fn 的上下文
 * @param[out]    diag    诊断码输出，可为空
 * @param[out]    halted  是否已执行到 HALT，不可为空；为 1 时本次为最后一步
 * @return        int32_t 单步结果
 *              - AXK_OK: 本步执行完成
 *              - AXK_ERROR: 参数为空、能力缺失、能力失败或 VM 故障
 * @note  供调试器、观察器与上层调度按步驱动；正常执行请用 axk_vm_run
 */
int32_t axk_vm_step(axk_vm_t *vm, axk_vm_cap_fn cap_fn, void *ctx, axk_diag_t *diag, uint8_t *halted);

/**
 * @brief 解释执行程序，直到 HALT 或故障
 *
 * @param[in,out] vm      虚拟机上下文，不可为空
 * @param[in]     cap_fn  能力调用回调，可为空；为空时遇到能力指令判为能力缺失
 * @param[in]     ctx     透传给 cap_fn 的上下文
 * @param[out]    diag    诊断码输出，可为空
 * @return        int32_t 执行结果
 *              - AXK_OK: 正常 HALT
 *              - AXK_ERROR: 参数为空、能力缺失或调用失败、VM 故障、步数超限
 * @note  失败即中止并上报，不静默跳过；对应当前口径 COMPUTE 消费 1 个入参
 */
int32_t axk_vm_run(axk_vm_t *vm, axk_vm_cap_fn cap_fn, void *ctx, axk_diag_t *diag);

#endif /* AXK_VM_H */
