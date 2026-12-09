/**
 * @file    axk_prog.h
 * @brief   运行文件在芯片侧的常驻结构，以及解码期校验
 * @author  Ai-Thinker AiPi 团队
 * @date    2026-12-03
 *
 * 口径：芯片只认 axk_prog_t（指令序列 + 能力引用表 + 版本），不存在边表。
 */
#ifndef AXK_PROG_H
#define AXK_PROG_H

#include <stdint.h>

#include "axk/common/axk_config.h"
#include "axk/common/axk_errcode.h"

/**
 * @brief 一条字节码指令
 * @note  a 的含义随 op 变化：READ/COMPUTE/CALL 是能力引用表下标，STORE/LOADVAR 是变量下标
 */
typedef struct axk_instr {
    uint8_t     op;             /**< 操作码，见 axk_vm.h 的 axk_opcode */
    uint8_t     a;              /**< 操作数 A：能力引用下标或变量下标 */
    int16_t     arg;            /**< 操作数 B：常量或绝对指令下标 */
} axk_instr_t;

/**
 * @brief 能力引用表项：编译期由能力名解析出的主键
 */
typedef struct axk_cap_ref {
    uint8_t     plugin_id;                  /**< 插件编号 */
    uint8_t     cap_id;                     /**< 能力编号 */
    char        name[AXK_CAP_NAME_LEN];     /**< 人类可读别名，仅诊断用 */
} axk_cap_ref_t;

/**
 * @brief 运行文件解码后的常驻结构
 */
typedef struct axk_prog {
    uint16_t        version;                            /**< 运行文件版本 */
    uint16_t        instr_cnt;                          /**< 有效指令条数 */
    axk_instr_t     instr[AXK_IR_MAX];                  /**< 指令序列 */
    uint16_t        cap_cnt;                            /**< 有效能力引用条数 */
    axk_cap_ref_t   cap_ref[AXK_PROG_CAP_MAX];          /**< 能力引用表 */
} axk_prog_t;

/**
 * @brief 解码期校验运行文件，不通过则拒绝装载
 *
 * @param[in]  prog     待校验的程序结构，不可为空
 * @param[out] diag     诊断码输出，可为空；为空时不回传诊断
 * @return     int32_t  校验结果
 *              - AXK_OK: 通过
 *              - AXK_ERROR: 参数为空、版本不符、条数为零或超上限
 *              - AXK_ERROR: 非法操作码、跳转目标越界、能力下标或变量下标越界
 * @note  对应技术定稿 §9：跳转越界必须在解码期拒绝，不得进入 VM
 * @see   axk_prog_decode
 */
int32_t axk_prog_validate(const axk_prog_t *prog, axk_diag_t *diag);

#endif /* AXK_PROG_H */
