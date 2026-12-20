/**
 * @file    axk_persist.h
 * @brief   掉电保存共用镜像层（内核共享头，param/state 用；不建议消费仓直接调用）：24 字节头 + A/B 双份 + CRC32 + 写序
 * @author  Ai-Thinker AiPi 团队
 * @date    2026-12-14
 *
 * 口径（见 docs/state-param-contract.md）：
 *   - 每份镜像 = 24 字节头 + 载荷，占一个擦除扇区；A/B 两份交替写；
 *   - 写序：擦除非当前份 → 写载荷 → 回读逐字节比对 → 最后写头（头是提交点）；
 *   - 头里 hdr_crc 覆盖偏移 0..19，payload_crc 覆盖载荷，seq 递增，schema_ver 管迁移；
 *   - 存储访问直接复用 `axk_slot_io_t`（Flash 读/写/擦由消费仓实现，内核只调用它）。
 */
#ifndef AXK_PERSIST_H
#define AXK_PERSIST_H

#include <stdint.h>

#include "axk/common/axk_errcode.h"
#include "axk/service/axk_slot.h"

/** @brief 镜像头字节数 */
#define AXK_PERSIST_HDR_BYTES  24U

/** @brief 镜像头魔数（"AXKP"，小端字节序 41 58 4B 50） */
#define AXK_PERSIST_MAGIC      0x504B5841U

/** @brief 镜像格式版本 */
#define AXK_PERSIST_VER        1U

/** @brief flags：bit0 = 有效数据（提交点）；其余保留必须 0 */
#define AXK_PERSIST_FLAG_VALID 0x01U

/** @brief 扇区字节数上限（防偏移计算溢出） */
#define AXK_PERSIST_SECTOR_MAX 0x10000000U

/**
 * @brief 解析后的镜像头
 */
typedef struct axk_persist_hdr {
    uint8_t  ver;         /**< 镜像格式版本 */
    uint8_t  flags;       /**< bit0 = 有效数据 */
    uint16_t payload_len; /**< 载荷字节数 */
    uint32_t seq;         /**< 写入序号（递增） */
    uint32_t payload_crc; /**< CRC32(载荷) */
    uint16_t schema_ver;  /**< 载荷结构版本（迁移用） */
    uint16_t reserved;    /**< 保留 0 */
    uint32_t hdr_crc;     /**< CRC32(头偏移 0..19) */
} axk_persist_hdr_t;

/**
 * @brief 序列化镜像头（小端固定布局，自动算 hdr_crc）
 *
 * @param[out] out 24 字节输出，不可为空
 * @param[in]  h   头部字段，不可为空；ver/flags/hdr_crc 由本函数填
 * @return         无
 */
void axk_persist_hdr_put(uint8_t out[AXK_PERSIST_HDR_BYTES], const axk_persist_hdr_t *h);

/**
 * @brief 解析并校验镜像头（纯内存，不读 Flash）
 *
 * @param[in]  raw          24 字节原始头，不可为空
 * @param[in]  sector_bytes 扇区字节数（用于判 payload_len 是否越界）
 * @param[out] out          解析结果，不可为空
 * @return     int32_t      1 = 合法；0 = 非法/空
 */
int32_t axk_persist_hdr_get(const uint8_t raw[AXK_PERSIST_HDR_BYTES], uint32_t sector_bytes,
                            axk_persist_hdr_t *out);

/**
 * @brief 探测某一份镜像的头
 *
 * @param[in]  io           存储接口，不可为空；read 回调不可为空
 * @param[in]  off          该份扇区在区域内的起点偏移
 * @param[in]  sector_bytes 扇区字节数
 * @param[out] hdr          解析结果，不可为空；无效时清零
 * @param[out] nonblank     可为空；输出 1 表示头部不是全 0xFF（即写过或写过一半）
 * @return     int32_t      1 = 头合法；0 = 头非法/空白；AXK_ERROR = 读失败
 */
int32_t axk_persist_probe(const axk_slot_io_t *io, uint32_t off, uint32_t sector_bytes,
                          axk_persist_hdr_t *hdr, uint8_t *nonblank);

/**
 * @brief 判断序号 a 是否比 b 更新（32 位回绕安全的差值比较）
 *
 * @param[in] a 序号 a
 * @param[in] b 序号 b
 * @return    int32_t 1 = a 更新；0 = 不更新或相等（相等时由调用方决定，通常选 A）
 */
int32_t axk_persist_seq_newer(uint32_t a, uint32_t b);

/**
 * @brief 提交一份新镜像：擦目标扇区 → 写载荷 → 回读逐字节比对 → 写头（提交点）
 *
 * @param[in]  io           存储接口，不可为空；read/write/erase 回调都要有
 * @param[in]  sector_bytes 扇区字节数（≥ 24 + payload_len）
 * @param[in]  active       当前有效份：0=A、1=B、其它（如 0xFF）=无有效份
 * @param[in]  seq          当前序号（新镜像写 seq + 1，回绕安全）
 * @param[in]  schema_ver   载荷结构版本
 * @param[in]  payload      载荷，不可为空
 * @param[in]  payload_len  载荷字节数（1..0xFFFF 且 ≤ sector_bytes - 24）
 * @param[out] out_active   提交成功后新的有效份（0/1），不可为空
 * @param[out] out_seq      提交成功后的新序号，不可为空
 * @return     int32_t      AXK_OK 成功（头已写出）；AXK_ERROR 失败（旧份仍有效）
 * @note   失败时**不保证**目标扇区内容完整，但该份头不会合法，下次启动自然回退另一份；
 *         本函数不修改调用方的 RAM 值，失败后可重试；需要约 32 字节栈。
 */
int32_t axk_persist_commit(const axk_slot_io_t *io, uint32_t sector_bytes, uint8_t active,
                           uint32_t seq, uint16_t schema_ver, const uint8_t *payload,
                           uint32_t payload_len, uint8_t *out_active, uint32_t *out_seq);

#endif /* AXK_PERSIST_H */
