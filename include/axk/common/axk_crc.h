/**
 * @file    axk_crc.h
 * @brief   公共校验算法：CRC16/XMODEM（数据链路）与 CRC32（运行文件/程序槽）
 * @author  Ai-Thinker AiPi 团队
 * @date    2026-12-14
 *
 * 口径：两个算法都必须逐位实现、不占查表空间（Flash 与栈都紧），
 *       结果与既有实现逐字节一致——否则运行文件 v2 与程序槽的历史数据会校验失败。
 *
 * 算法出处：
 *   - CRC16/XMODEM：poly 0x1021，init 0x0000，MSB first，不反射、不异或输出。
 *     与 XMODEM-CRC / YMODEM 的块校验同族，链路层用它。
 *   - CRC32：poly 0xEDB88320（反射），init 0xFFFFFFFF，xorout 0xFFFFFFFF。
 *     与 `axk_slot_crc32`、运行文件 v2 尾部校验完全一致。
 */
#ifndef AXK_CRC_H
#define AXK_CRC_H

#include <stdint.h>

/**
 * @brief 计算 CRC16/XMODEM
 *
 * @param[in] p 数据，n > 0 时不可为空
 * @param[in] n 字节数，可为 0
 * @return    uint16_t CRC16 值；n == 0 或 p 为空时返回 0
 */
uint16_t axk_crc16_xmodem(const uint8_t *p, uint32_t n);

/**
 * @brief 计算 CRC32（与运行文件 v2 / 程序槽同一多项式）
 *
 * @param[in] p 数据，n > 0 时不可为空
 * @param[in] n 字节数，可为 0
 * @return    uint32_t CRC32 值；n == 0 或 p 为空时返回 0
 */
uint32_t axk_crc32(const uint8_t *p, uint32_t n);

#endif /* AXK_CRC_H */
