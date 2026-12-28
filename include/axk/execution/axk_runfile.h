/**
 * @file    axk_runfile.h
 * @brief   运行文件 AXK-RUN v1..v4 解码：CBOR 字节流 → axk_prog_t
 * @author  Ai-Thinker AiPi 团队
 * @date    2026-12-10
 *
 * 口径：字节级格式见 `docs/runfile-v1.md`。本入口只做结构解析与字段范围校验，
 *       跳转目标、能力下标、变量下标等语义校验仍由 `axk_prog_validate()` 收口，
 *       与 `.axk` 文本装载共用同一份校验实现，语义不漂移。
 */
#ifndef AXK_RUNFILE_H
#define AXK_RUNFILE_H

#include <stdint.h>

#include "axk/common/axk_config.h"
#include "axk/common/axk_errcode.h"
#include "axk/execution/axk_prog.h"

/**
 * @brief 把运行文件字节流解码为芯片侧常驻结构
 *
 * @param[in]  buf   运行文件字节流，不可为空
 * @param[in]  len   字节数，必须落在 1..AXK_RUNFILE_MAX
 * @param[out] prog  解码目标，不可为空；失败时整块清零，调用方不得继续使用
 * @param[out] diag  诊断码输出，可为空；为空时不回传诊断
 * @return     int32_t 解码结果
 *              - AXK_OK: 结构合法且 axk_prog_validate 通过
 *              - AXK_ERROR: 参数为空、版本不符、结构非法、字段越界、尾随字节、
 *                           长度超上限，或语义校验不通过
 * @note  格式约束（全部为拒绝条件，带诊断 AXK_DIAG_IR_INVALID）：
 *        - 只接受确定长度编码；最小编码强制（保证同一程序编出同一串字节）；
 *        - 只接受主类型 0/1/3/4/5；拒绝字节串、标签、浮点；
 *        - v1..v3 顶层 map 恰好 3 个键（"v" / "code" / "caps"）；v4 恰好 4 个键（追加 "trig"），
 *          键唯一、顺序不限；
 *        - `code` 每条恰好 3 元素；`caps` 在 v1/v2 每条恰好 3 元素，v3 每条恰好 4 元素
 *          （追加 channel 0..AXK_CAP_CH_MAX）；
 *        - v4 的 `caps` 同 v3（4 元素）；`trig` 每条恰好 3 元素 [pid, cid, channel 0..AXK_CAP_CH_MAX]，
 *          最多 AXK_TRIG_MAX 条；v4 必须带 "trig" 键（可为空数组），非 v4 不得出现 "trig"；
 *        - `name` 1..AXK_CAP_NAME_LEN-1 字节且不含 '\0'；
 *        - 顶层之后不得有尾随字节。
 *        入口参数为空时不改写诊断码，与 axk_prog_load 的口径一致。
 * @see   axk_prog_validate
 */
int32_t axk_runfile_decode(const uint8_t *buf, uint32_t len, axk_prog_t *prog, axk_diag_t *diag);

/**
 * @brief 解码结果附加信息
 */
typedef struct axk_runfile_info {
    uint8_t version;    /**< 格式版本：LEGACY(1)/CRC(2)/CHANNEL(3)/RULE(4) */
    uint8_t crc_ok;     /**< 1 表示 CRC 已校验通过；0 表示该版本无 CRC */
    uint8_t signed_ok;  /**< 1 表示签名校验通过；0 表示未配置校验器 */
} axk_runfile_info_t;

/**
 * @brief 签名/完整性校验回调（可选）
 *
 * @param[in] buf 运行文件全文（含尾部 CRC），不可为空
 * @param[in] len 字节数
 * @return    int32_t AXK_OK 通过；AXK_ERROR 拒绝
 * @note 仅在结构解析与 CRC 校验通过后调用；未注册时不校验签名。
 */
typedef int32_t (*axk_runfile_verify_fn)(const uint8_t *buf, uint32_t len);

/**
 * @brief 注册签名校验器（可选，进程级）
 *
 * @param[in] fn 校验回调；传 NULL 表示取消
 * @note 典型用法：产品侧在这里做公钥验签。内核不内置密码学实现。
 */
void axk_runfile_set_verifier(axk_runfile_verify_fn fn);

/**
 * @brief 解码并给出附加信息
 *
 * @param[in]  buf   运行文件字节流，不可为空
 * @param[in]  len   字节数，1..AXK_RUNFILE_MAX
 * @param[out] prog  解码目标，不可为空；失败时整块清零
 * @param[out] diag  诊断码输出，可为空
 * @param[out] info  附加信息，可为空
 * @return     int32_t AXK_OK 成功；AXK_ERROR 结构、完整性、签名或语义非法
 * @note **v1（无 CRC）仍被接受但标记 crc_ok=0**；v2/v3/v4 必须带 4 字节尾部 CRC，
 *       缺失或校验失败一律拒绝（不得进入 VM）。v2 的 caps 为 3 元素（channel 隐含 AUTO=0），
 *       v3/v4 的 caps 为 4 元素（末尾 channel）；v4 追加 "trig" 键（可为空）。版本与形状必须匹配。
 */
int32_t axk_runfile_decode_ex(const uint8_t *buf, uint32_t len, axk_prog_t *prog, axk_diag_t *diag,
                              axk_runfile_info_t *info);

#endif /* AXK_RUNFILE_H */
