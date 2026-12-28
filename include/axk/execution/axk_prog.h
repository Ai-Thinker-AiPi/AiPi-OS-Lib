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

/** @brief 能力引用通道绑定：未指定（v1/v2 旧格式；本地或唯一匹配时自动解析） */
#define AXK_CAP_CH_AUTO         0U
/** @brief 能力引用通道绑定：CH1（host-control source CH1） */
#define AXK_CAP_CH_CH1          1U
/** @brief 能力引用通道绑定：CH2 */
#define AXK_CAP_CH_CH2          2U
/** @brief 能力引用通道绑定：CH3 */
#define AXK_CAP_CH_CH3          3U
/** @brief 能力引用通道绑定：CH4 */
#define AXK_CAP_CH_CH4          4U
/** @brief 能力引用通道绑定：CH5 */
#define AXK_CAP_CH_CH5          5U
/** @brief 能力引用通道绑定：CH6 */
#define AXK_CAP_CH_CH6          6U
/** @brief 能力引用通道绑定：Power（host-control source power） */
#define AXK_CAP_CH_POWER        7U
/** @brief 通道绑定合法值上界 */
#define AXK_CAP_CH_MAX          AXK_CAP_CH_POWER

/**
 * @brief 能力引用表项：编译期由能力名解析出的主键与通道绑定
 *
 * @note channel=0（AXK_CAP_CH_AUTO）表示未显式绑定：
 *       - v1/v2 运行文件没有该字段，解码后恒为 0；
 *       - v3 起必须由编译器显式写入 1..6（CH1..CH6）或 7（Power），本地能力用 0。
 *       v3 的多实例同型号插件必须各自带不同通道，路由层不得用“第一个命中”兜底。
 */
typedef struct axk_cap_ref {
    uint8_t     plugin_id;                  /**< 插件编号 */
    uint8_t     cap_id;                     /**< 能力编号 */
    char        name[AXK_CAP_NAME_LEN];     /**< 人类可读别名，仅诊断用 */
    uint8_t     channel;                    /**< 通道绑定，取值 AXK_CAP_CH_* */
} axk_cap_ref_t;

/**
 * @brief v4 事件触发描述：一条匹配规则 [plugin_id, cap_id, channel]
 *
 * @note channel 取值 AXK_CAP_CH_*：0 表示不限定来源（只按 plugin_id + cap_id 匹配），
 *       1..6 = CH1..CH6，7 = Power。事件匹配是边沿语义：一次触发通知最多唤醒一次执行。
 */
typedef struct axk_trig_ref {
    uint8_t     plugin_id;                  /**< 插件编号 */
    uint8_t     cap_id;                     /**< 能力（事件）编号 */
    uint8_t     channel;                    /**< 来源通道，0=不限，取值 AXK_CAP_CH_* */
} axk_trig_ref_t;

/**
 * @brief 运行文件解码后的常驻结构
 */
typedef struct axk_prog {
    uint16_t        version;                            /**< 运行文件版本 */
    uint16_t        instr_cnt;                          /**< 有效指令条数 */
    axk_instr_t     instr[AXK_IR_MAX];                  /**< 指令序列 */
    uint16_t        cap_cnt;                            /**< 有效能力引用条数 */
    axk_cap_ref_t   cap_ref[AXK_PROG_CAP_MAX];          /**< 能力引用表 */
    uint16_t        trig_cnt;                           /**< v4 有效触发描述条数（v1..v3 恒为 0） */
    axk_trig_ref_t  trig[AXK_TRIG_MAX];                 /**< v4 事件触发表 */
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
 *              - AXK_ERROR: WAIT/TIME 出现在 v1..v3、触发通道越界或触发条数超上限
 * @note  对应技术定稿 §9：跳转越界必须在解码期拒绝，不得进入 VM
 *        v4（AXK_RUNFILE_VER_RULE）才允许 AXK_OP_WAIT / AXK_OP_TIME 与非空触发表；
 *        v1..v3 必须保持 trig_cnt == 0，操作码集合与旧行为不变。
 * @see   axk_prog_decode
 */
int32_t axk_prog_validate(const axk_prog_t *prog, axk_diag_t *diag);

/**
 * @brief 把 .axk 文本程序装载成运行文件结构，先校验后装载
 *
 * @param[in]  text  程序文本，以 '\0' 结尾，不可为空
 * @param[out] prog  程序结构，不可为空；失败时整块清零，调用方不得继续使用
 * @param[out] diag  诊断码输出，可为空；为空时不回传诊断
 * @return     int32_t 装载结果
 *              - AXK_OK: 解析完成且 axk_prog_validate 通过
 *              - AXK_ERROR: 参数为空、格式非法、条数或下标越界、校验不通过
 * @note  文本格式：`cap <下标> <plugin_id> <cap_id> <别名>` 声明能力引用，
 *        其余行为 `<助记符> <操作数>`；空行与 `#` 开头的行忽略。
 *        解析只写本地计数，收尾必须通过 axk_prog_validate 才返回成功；
 *        失败一律回传 AXK_DIAG_IR_INVALID（产物非法），且不动态分配内存。
 *        参数为空时不改写诊断码，与 axk_prog_validate 的口径一致。
 * @see   axk_prog_validate
 */
int32_t axk_prog_load(const char *text, axk_prog_t *prog, axk_diag_t *diag);

/**
 * @brief 内核自检：用内部常量程序做 validate → run，能力调用走内建桩
 *
 * @param[out] diag  诊断码输出，可为空；为空时不回传诊断
 * @return     int32_t 自检结果
 *              - AXK_OK: 校验、执行与结果比对全部通过
 *              - AXK_ERROR: 校验失败、执行失败或结果不符，诊断码给出首个故障语义
 * @note  不读 Flash、不写串口、不调用 OSAL，只用常量区与栈上数据；
 *        无静态可写状态，可重复调用且每次结果一致。消费方启动自检第一步即可用。
 */
int32_t axk_kernel_selftest(axk_diag_t *diag);

/**
 * @brief 用调用方给定的程序跑一遍自检流程，供用例注入损坏程序验证失败回传
 *
 * @param[in]  prog  待自检的程序，不可为空
 * @param[out] diag  诊断码输出，可为空；为空时不回传诊断
 * @return     int32_t 自检结果
 *              - AXK_OK: 校验并通过内建桩执行到 HALT
 *              - AXK_ERROR: 参数为空、校验失败或执行失败
 * @note  与 axk_kernel_selftest 共用同一套内建能力桩；桩不认识的能力主键按
 *        AXK_DIAG_CAP_FAIL 上报。本入口只做 validate → run，不与常量程序比对结果。
 */
int32_t axk_prog_selftest(const axk_prog_t *prog, axk_diag_t *diag);

#endif /* AXK_PROG_H */
