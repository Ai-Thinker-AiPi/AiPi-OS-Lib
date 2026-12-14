/**
 * @file    axk_logdump.h
 * @brief   日志环形缓冲（logdump）：按行缓存、线性化快照、截断/丢弃计数（无动态内存、无 printf）
 * @author  Ai-Thinker AiPi 团队
 * @date    2026-12-14
 *
 * 定位：只做"环形缓存 + 快照导出"；怎么把快照送出去（link / UART / 控制台）由消费仓决定。
 * 本模块**不依赖 console、不依赖 axk_link、不调 OSAL**，纯逻辑、可在主机上测透。
 *
 * 口径（contract v1.0，见 docs/console-logdump-contract.md）：
 *   - 每条记录 = 2 字节小端长度头 + 行文本（**不含换行**）；单行最多 AXK_LOGDUMP_LINE_MAX，
 *     超长截断并计入 truncated_lines；
 *   - 环形缓冲满时**挤掉最旧的行**并计入 dropped_lines（溢出可观测）；
 *   - 快照是"线性化文本"：每行以 '\n' 结尾、最旧在前；只拷贝完整行，放不下的行不拆半，
 *     置 truncated=1（截断保护）；快照不修改环形缓冲；
 *   - 快照只做一次有界拷贝（最多 BUF_BYTES 量级），不回调、不等待 → 不阻塞业务任务；
 *   - 单生产者：append/status/snapshot 在任务上下文调用，内核不加锁；
 *   - 实例 `axk_logdump_t` 约 1.1 KB，必须静态分配。
 */
#ifndef AXK_LOGDUMP_H
#define AXK_LOGDUMP_H

#include <stdint.h>

#include "axk/common/axk_errcode.h"

/** @brief 环形缓冲字节数（含每行 2 字节记录头） */
#define AXK_LOGDUMP_BUF_BYTES   1024U

/** @brief 单行文本最大字节数（不含换行，也不含 2 字节记录头） */
#define AXK_LOGDUMP_LINE_MAX    128U

/**
 * @brief 统计快照（给日志、协议或上位机读）
 */
typedef struct axk_logdump_stats {
    uint32_t records;          /**< 当前缓存的行数 */
    uint32_t bytes;            /**< 当前占用字节数（记录头 + 文本） */
    uint32_t lines_total;      /**< 累计写入行数（含被截断/被挤掉的） */
    uint32_t text_bytes_total; /**< 累计写入文本字节数（截断后的长度） */
    uint32_t dropped_lines;    /**< 累计因缓冲满被挤掉的最旧行数 */
    uint32_t truncated_lines;  /**< 累计因超过 LINE_MAX 被截断的行数 */
} axk_logdump_stats_t;

/**
 * @brief 日志环形缓冲实例（必须静态分配）
 */
typedef struct axk_logdump {
    uint8_t  buf[AXK_LOGDUMP_BUF_BYTES]; /**< 环形字节区 */
    uint32_t head;             /**< 下一个写入位置 */
    uint32_t used;             /**< 当前占用字节数 */
    uint32_t records;          /**< 当前行数 */
    uint32_t lines_total;      /**< 累计写入行数 */
    uint32_t text_bytes_total; /**< 累计写入文本字节数 */
    uint32_t dropped_lines;    /**< 累计被挤掉的行数 */
    uint32_t truncated_lines;  /**< 累计被截断的行数 */
    uint8_t  initialized;      /**< 1 = 已初始化 */
} axk_logdump_t;

/**
 * @brief 初始化（清空环形缓冲与计数）
 *
 * @param[out] ld 实例，不可为空
 * @return     int32_t AXK_OK 成功；AXK_ERROR 参数为空
 */
int32_t axk_logdump_init(axk_logdump_t *ld);

/**
 * @brief 追加一行日志（不含换行；超长截断、缓冲满挤掉最旧行）
 *
 * @param[in,out] ld   实例，不可为空且已初始化
 * @param[in]     line 行文本，len > 0 时不可为空
 * @param[in]     len  文本字节数
 * @return        int32_t AXK_OK 成功；AXK_ERROR 参数非法
 * @note 超过 `AXK_LOGDUMP_LINE_MAX` 的部分丢弃并计入 `truncated_lines`；
 *       插入前若空间不足，按"最旧的行"逐行挤掉（计入 `dropped_lines`）。
 */
int32_t axk_logdump_append(axk_logdump_t *ld, const char *line, uint32_t len);

/**
 * @brief 读统计
 *
 * @param[in]  ld  实例，不可为空且已初始化
 * @param[out] out 统计输出，不可为空
 * @return     int32_t AXK_OK 成功；AXK_ERROR 参数非法
 */
int32_t axk_logdump_status(const axk_logdump_t *ld, axk_logdump_stats_t *out);

/**
 * @brief 线性化快照：把当前缓存按"最旧→最新"导出为文本（每行 '\n' 结尾）
 *
 * @param[in]  ld        实例，不可为空且已初始化
 * @param[out] out       输出缓冲；cap > 0 时不可为空；cap == 0 时可为空
 * @param[in]  cap       输出缓冲容量
 * @param[out] out_len   实际写入字节数（可为空）
 * @param[out] truncated 1 = 有行因容量不足未写入（可为空）
 * @return     int32_t   AXK_OK 成功；AXK_ERROR 参数非法
 * @note 只拷贝完整行（行文本 + '\n'），不会把一行拆成半截；
 *       快照不修改环形缓冲（可在业务任务里安全调用，有界 O(used)）。
 */
int32_t axk_logdump_snapshot(const axk_logdump_t *ld, char *out, uint32_t cap,
                             uint32_t *out_len, uint8_t *truncated);

/**
 * @brief 清空环形缓冲并清零全部计数
 *
 * @param[in,out] ld 实例，不可为空且已初始化
 * @return        int32_t AXK_OK 成功；AXK_ERROR 参数非法
 */
int32_t axk_logdump_clear(axk_logdump_t *ld);

#endif /* AXK_LOGDUMP_H */
