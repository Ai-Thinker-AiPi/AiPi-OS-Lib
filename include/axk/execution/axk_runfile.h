/**
 * @file    axk_runfile.h
 * @brief   运行文件 AXK-RUN v1 解码：CBOR 字节流 → axk_prog_t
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
 *        - 顶层 map 恰好 3 个键（"v" / "code" / "caps"），键唯一、顺序不限；
 *        - `code` 每条恰好 3 元素，`caps` 每条恰好 3 元素；
 *        - `name` 1..AXK_CAP_NAME_LEN-1 字节且不含 '\0'；
 *        - 顶层之后不得有尾随字节。
 *        入口参数为空时不改写诊断码，与 axk_prog_load 的口径一致。
 * @see   axk_prog_validate
 */
int32_t axk_runfile_decode(const uint8_t *buf, uint32_t len, axk_prog_t *prog, axk_diag_t *diag);

#endif /* AXK_RUNFILE_H */
