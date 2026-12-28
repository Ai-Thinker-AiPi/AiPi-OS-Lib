/**
 * @file    axk_vm.h
 * @brief   字节码虚拟机：指令集与执行上下文
 * @author  Ai-Thinker AiPi 团队
 * @date    2026-12-03
 *
 * 口径：栈机（10 个基础操作码 + v4 的 WAIT/TIME），栈/变量/指令全部静态定长，无 malloc。
 */
#ifndef AXK_VM_H
#define AXK_VM_H

#include <stdint.h>

#include "axk/common/axk_config.h"
#include "axk/common/axk_errcode.h"
#include "axk/execution/axk_prog.h"

/**
 * @brief 操作码（12 个，数量与枚举自证；WAIT/TIME 仅 v4 合法）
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
    AXK_OP_WAIT     = 0x0A,     /**< v4：非阻塞挂起 arg 毫秒，保存 pc/变量并让出本次 tick */
    AXK_OP_TIME     = 0x0B,     /**< v4：压入单调秒（now_ms / 1000，int16 回绕），a=0 且 arg=0 */
    AXK_OP_LIMIT    = 0x0C      /**< 操作码上界，非合法指令 */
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
 * @brief 虚拟机执行状态（v4 调度用；v2/v3 每次激活由 axk_vm_init 复位）
 */
typedef enum axk_vm_state {
    AXK_VM_STATE_RUN  = 0,      /**< 可执行/正在执行（含新一次激活的起点） */
    AXK_VM_STATE_WAIT = 1,      /**< 挂在 AXK_OP_WAIT，等待 wake_ms 到期恢复 */
    AXK_VM_STATE_HALT = 2       /**< 已执行到 HALT */
} axk_vm_state_t;

/**
 * @brief 虚拟机执行上下文
 */
typedef struct axk_vm {
    const axk_prog_t *prog;                     /**< 当前程序，执行期间不可变 */
    int16_t           stack[AXK_STACK_MAX];     /**< 求值栈 */
    uint16_t          sp;                       /**< 栈顶下标，指向下一个空位 */
    uint16_t          pc;                       /**< 当前指令下标 */
    int16_t           var[AXK_VAR_MAX];         /**< 变量区（v4 跨周期保留，仅加载/重载/摘除清零） */
    uint32_t          now_ms;                   /**< 当前单调毫秒（调度器每次派发前写入；TIME 取 now_ms/1000） */
    uint32_t          wake_ms;                  /**< WAIT 的恢复时刻（绝对毫秒，与 now_ms 同基准） */
    uint8_t           state;                    /**< axk_vm_state_t */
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
 * @brief 扩展能力调用请求（带操作码与通道绑定）
 */
typedef struct axk_vm_cap_req {
    uint8_t            op;      /**< 触发指令：AXK_OP_READ / AXK_OP_COMPUTE / AXK_OP_CALL */
    const axk_cap_ref_t *ref;   /**< 能力引用表项，执行期间只读，不可为空 */
    int16_t            in;      /**< 入参：READ 固定 0；COMPUTE/CALL 为弹栈值 */
} axk_vm_cap_req_t;

/**
 * @brief 扩展能力回调：由运行时注入，携带操作码/通道绑定并可回传精确诊断码
 *
 * @param[in]  ctx  调用方上下文
 * @param[in]  req  本次能力调用请求（op/ref/in），不可为空
 * @param[out] out  出参，不可为空
 * @param[out] diag 诊断码输出，不可为空；成功时调用方忽略，失败时可写
 *                  AXK_DIAG_CAP_MISSING / AXK_DIAG_CAP_FAIL
 * @return     int32_t AXK_OK 成功；其它值失败（未写 diag 时 VM 按 CAP_FAIL 上报）
 * @note READ/COMPUTE 应读本地/缓存，不得在 VM tick 内阻塞握手；CALL 由运行时负责
 *       串行化与超时。旧 axk_vm_cap_fn 仍可用（忽略 op/channel，失败一律 CAP_FAIL）。
 */
typedef int32_t (*axk_vm_cap_ex_fn)(void *ctx, const axk_vm_cap_req_t *req, int16_t *out, axk_diag_t *diag);

/**
 * @brief 初始化虚拟机上下文
 *
 * @param[out] vm     待初始化的上下文，不可为空
 * @param[in]  prog   程序，不可为空，生命周期必须长于 vm
 * @return     int32_t 初始化结果
 *              - AXK_OK: 成功
 *              - AXK_ERROR: 参数为空
 * @note  清栈/pc/变量/状态并绑定程序，不校验程序；校验由 axk_prog_validate 负责。
 *        v4 程序只在加载/重载/摘除时调用本函数（清零变量）；周期激活用 axk_vm_rewind 保留变量。
 */
int32_t axk_vm_init(axk_vm_t *vm, const axk_prog_t *prog);

/**
 * @brief 为 v4 程序的下一次激活复位执行点（保留变量区，不清程序绑定）
 *
 * @param[in,out] vm 虚拟机上下文，不可为空且已绑定程序
 * @return    int32_t AXK_OK 成功；AXK_ERROR 参数为空
 * @note  只复位 pc/sp/求值栈/WAIT 状态，不清 var（跨周期状态），不改 prog/now_ms。
 *        v2/v3 的每次激活仍用 axk_vm_init（每周期清零变量）。
 */
int32_t axk_vm_rewind(axk_vm_t *vm);

/**
 * @brief 单步执行一条指令
 *
 * @param[in,out] vm      虚拟机上下文，不可为空
 * @param[in]     cap_fn  能力调用回调，可为空；为空时遇到能力指令判为能力缺失
 * @param[in]     ctx     透传给 cap_fn 的上下文
 * @param[out]    diag    诊断码输出，可为空
 * @param[out]    halted  是否已执行到 HALT，不可为空；为 1 时本次为最后一步
 * @return        int32_t 单步结果
 *              - AXK_OK: 本步执行完成（遇 WAIT 时 vm->state=AXK_VM_STATE_WAIT 且 halted=0）
 *              - AXK_ERROR: 参数为空、能力缺失、能力失败或 VM 故障
 * @note  供调试器、观察器与上层调度按步驱动；正常执行请用 axk_vm_run。
 *        v4 的 WAIT/TIME 以 vm->now_ms 为时间基准；调用方可直接写该字段（或由调度器写入）。
 */
int32_t axk_vm_step(axk_vm_t *vm, axk_vm_cap_fn cap_fn, void *ctx, axk_diag_t *diag, uint8_t *halted);

/**
 * @brief 单步执行一条指令并传递 op/通道绑定（扩展能力回调）
 *
 * @param[in,out] vm      虚拟机上下文，不可为空
 * @param[in]     cap_fn  扩展能力回调，可为空；为空时能力指令判 CAP_MISSING
 * @param[in]     ctx     透传给 cap_fn 的上下文
 * @param[out]    diag    诊断码输出，可为空
 * @param[out]    halted  是否已执行到 HALT，不可为空
 * @return        int32_t AXK_OK 成功；AXK_ERROR 失败
 * @note 其余语义与 axk_vm_step 一致；回调可写精确诊断码，未写时按 CAP_FAIL。
 */
int32_t axk_vm_step_ex(axk_vm_t *vm, axk_vm_cap_ex_fn cap_fn, void *ctx, axk_diag_t *diag,
                       uint8_t *halted);

/**
 * @brief 解释执行程序，直到 HALT 或故障
 *
 * @param[in,out] vm      虚拟机上下文，不可为空
 * @param[in]     cap_fn  能力调用回调，可为空；为空时遇到能力指令判为能力缺失
 * @param[in]     ctx     透传给 cap_fn 的上下文
 * @param[out]    diag    诊断码输出，可为空
 * @return        int32_t 执行结果
 *              - AXK_OK: 正常 HALT，或 v4 执行到 WAIT 让出（检查 vm->state == AXK_VM_STATE_WAIT）
 *              - AXK_ERROR: 参数为空、能力缺失或调用失败、VM 故障、步数超限
 * @note  失败即中止并上报，不静默跳过；对应当前口径 COMPUTE 消费 1 个入参。
 *        每次调用（首次激活或 WAIT 恢复后）独立享有 AXK_VM_MAX_STEPS 步预算，WAIT 本身占 1 步。
 */
int32_t axk_vm_run(axk_vm_t *vm, axk_vm_cap_fn cap_fn, void *ctx, axk_diag_t *diag);

/**
 * @brief 解释执行程序到 HALT 或故障（扩展能力回调，带 op/通道绑定）
 *
 * @param[in,out] vm      虚拟机上下文，不可为空
 * @param[in]     cap_fn  扩展能力回调，可为空
 * @param[in]     ctx     透传上下文
 * @param[out]    diag    诊断码输出，可为空
 * @return        int32_t AXK_OK 正常 HALT；AXK_ERROR 能力缺失/失败或 VM 故障
 * @see axk_vm_run
 */
int32_t axk_vm_run_ex(axk_vm_t *vm, axk_vm_cap_ex_fn cap_fn, void *ctx, axk_diag_t *diag);

#endif /* AXK_VM_H */
