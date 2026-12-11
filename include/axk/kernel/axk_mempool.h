/**
 * @file    axk_mempool.h
 * @brief   静态内存池：定长块分配，存储由调用方提供，不做堆分配
 * @author  Ai-Thinker AiPi 团队
 * @date    2026-12-06
 */
#ifndef AXK_MEMPOOL_H
#define AXK_MEMPOOL_H

#include <stdint.h>

#include "axk/common/axk_errcode.h"

/** @brief 单个池支持的最大块数 */
#define AXK_MEMPOOL_BLOCK_MAX   64U

/** @brief 内存池对象 */
typedef struct axk_mempool {
    uint8_t *base;              /**< 存储起点，由调用方提供 */
    uint32_t block_size;        /**< 单块字节数 */
    uint32_t block_cnt;         /**< 块数，1..AXK_MEMPOOL_BLOCK_MAX */
    uint64_t used_mask;         /**< 已用位图，bit n 对应第 n 块 */
} axk_mempool_t;

/**
 * @brief 初始化内存池
 *
 * @param[in,out] pool       内存池对象，不可为空
 * @param[in]     storage    存储区，不可为空，长度不小于 block_size*block_cnt；
 *                           **起点必须按 block_size 对齐**（块地址由它线性切分，
 *                           未对齐会在 init 阶段被拒绝，而不是运行期踩内存）
 * @param[in]     block_size 单块字节数，至少 8 且按 8 字节对齐
 * @param[in]     block_cnt  块数，1..AXK_MEMPOOL_BLOCK_MAX
 * @return        int32_t    AXK_OK 表示成功，参数非法返回 AXK_ERROR
 */
int32_t axk_mempool_init(axk_mempool_t *pool, void *storage, uint32_t block_size, uint32_t block_cnt);

/**
 * @brief 分配一块
 *
 * @param[in,out] pool 内存池对象，不可为空
 * @return        void * 块地址，池满或参数非法返回空指针
 */
void *axk_mempool_alloc(axk_mempool_t *pool);

/**
 * @brief 归还一块
 *
 * @param[in,out] pool  内存池对象，不可为空
 * @param[in]     block 块地址，必须来自本池且当前已分配
 * @return        int32_t AXK_OK 表示成功，参数非法返回 AXK_ERROR
 */
int32_t axk_mempool_free(axk_mempool_t *pool, void *block);

/**
 * @brief 查询已分配块数
 *
 * @param[in] pool 内存池对象，不可为空
 * @return    uint32_t 已分配块数，参数为空返回 0
 */
uint32_t axk_mempool_used(const axk_mempool_t *pool);

#endif /* AXK_MEMPOOL_H */
