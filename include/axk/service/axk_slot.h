/**
 * @file    axk_slot.h
 * @brief   程序槽管理：A/B 双槽、写坏可回滚
 * @author  Ai-Thinker AiPi 团队
 * @date    2026-12-12
 *
 * 定位：只管"哪个槽是当前程序、写新程序、坏了切回去"，**不做 Flash 驱动也不做 OTA**。
 * 存储访问由 `axk_slot_io_t` 注入（MCU 上用 `axk_port.flash_*`，主机上用 RAM 后端的用例），
 * 所以回滚逻辑可以在 PC 上把断电、位翻转、写一半全部模拟出来。
 *
 * 为什么需要它：运行文件 v2 有了 CRC 判据，才谈得上"识别写坏 → 自动切回上一版"。
 * 没有完整性校验时，A/B 槽只能解决"写不进去"，解决不了"写进去是坏的"。
 *
 * 槽布局（每个槽 = 1 个头部扇区 + 1 个数据扇区，共 8 KB）：
 *
 *   偏移 0      ：32 字节槽头（magic/seq/len/crc/state/tries/头 CRC）
 *   偏移 4096   ：程序字节（≤ AXK_RUNFILE_MAX）
 *
 * 写入顺序是"先擦头 → 写数据 → 校验回读 → 最后写头"：
 * 任何一步断电，头部都不合法，该槽不会被选中——不需要事务日志。
 */
#ifndef AXK_SLOT_H
#define AXK_SLOT_H

#include <stdint.h>

#include "axk/common/axk_config.h"
#include "axk/common/axk_errcode.h"

/** @brief 槽数量（A/B） */
#define AXK_SLOT_COUNT          2U

/** @brief 槽头占用一个擦除粒度，数据区紧随其后 */
#define AXK_SLOT_DATA_OFFSET    4096U

/** @brief 单个槽占用的字节数（2 个扇区） */
#define AXK_SLOT_BYTES          (AXK_SLOT_DATA_OFFSET * 2U)

/** @brief 槽头魔数（"AXKS"） */
#define AXK_SLOT_MAGIC          0x534B5841U

/** @brief 槽头结构版本 */
#define AXK_SLOT_HDR_VER        1U

/** @brief 启动尝试上限：PENDING 槽连续启动失败这么多次就回滚 */
#define AXK_SLOT_MAX_TRIES      3U

/**
 * @brief 槽状态
 */
typedef enum axk_slot_state {
    AXK_SLOT_STATE_EMPTY   = 0, /**< 空/从未写过 */
    AXK_SLOT_STATE_PENDING = 1, /**< 已写入，等待"启动成功"确认 */
    AXK_SLOT_STATE_VALID   = 2, /**< 确认可用（当前或上一版） */
    AXK_SLOT_STATE_BAD     = 3  /**< 校验失败或连续启动失败 */
} axk_slot_state_t;

/**
 * @brief 存储后端（MCU 上接 flash_*，主机上接 RAM）
 */
typedef struct axk_slot_io {
    int32_t (*read)(void *ctx, uint32_t off, void *buf, uint32_t len);   /**< 读，off 相对槽区起点 */
    int32_t (*write)(void *ctx, uint32_t off, const void *buf, uint32_t len); /**< 写（擦后即可写） */
    int32_t (*erase)(void *ctx, uint32_t off, uint32_t len);            /**< 擦，按擦除粒度对齐 */
    void    *ctx;                                                        /**< 回调上下文 */
} axk_slot_io_t;

/**
 * @brief 槽头（32 字节，落盘布局）
 */
typedef struct axk_slot_hdr {
    uint32_t magic;         /**< AXK_SLOT_MAGIC */
    uint32_t seq;           /**< 递增序号：有效槽里取最大者为当前 */
    uint32_t len;           /**< 程序字节数，1..AXK_RUNFILE_MAX */
    uint32_t crc;           /**< 程序区 CRC32 */
    uint8_t  state;         /**< axk_slot_state_t */
    uint8_t  ver;           /**< AXK_SLOT_HDR_VER */
    uint8_t  tries;         /**< 已尝试启动次数（PENDING 时累加） */
    uint8_t  reserved;
    uint32_t hdr_crc;       /**< 头部前 28 字节的 CRC32 */
} axk_slot_hdr_t;

/**
 * @brief 槽管理实例
 */
typedef struct axk_slot {
    axk_slot_io_t     io;           /**< 存储后端 */
    axk_slot_hdr_t    hdr[AXK_SLOT_COUNT]; /**< 最近一次读到的槽头 */
    uint32_t          seq_max;      /**< 见过的最大 seq（保证新写入单调递增） */
    int32_t           active;       /**< 当前槽：0/1，-1 表示无可用槽 */
    uint8_t           initialized;  /**< 1 表示已初始化 */
    uint8_t           writing;      /**< 1 表示正在写某个槽 */
    uint8_t           write_idx;    /**< 正在写的槽号 */
    uint32_t          write_off;    /**< 已写入数据区的字节数 */
} axk_slot_t;

/**
 * @brief 初始化：扫描两个槽，选出当前程序槽
 *
 * @param[out] s  实例，不可为空
 * @param[in]  io 存储后端，不可为空且三个回调都要有；结构体被复制
 * @return     int32_t AXK_OK 扫描完成（**没有可用槽也算成功**，active = -1）；
 *                     AXK_ERROR 参数非法或读取失败
 * @note 判定顺序：头合法性 → 程序 CRC → 取 seq 最大的 VALID/PENDING 槽。
 *       校验失败的槽被标记为 BAD（下一次 commit 时才会真正落盘）。
 */
int32_t axk_slot_init(axk_slot_t *s, const axk_slot_io_t *io);

/**
 * @brief 读当前槽号
 *
 * @param[in]  s   实例，不可为空
 * @param[out] idx 槽号 0/1，不可为空
 * @return     int32_t AXK_OK 成功；AXK_ERROR 无可用槽
 */
int32_t axk_slot_active(const axk_slot_t *s, uint8_t *idx);

/**
 * @brief 把某个槽的程序读出来
 *
 * @param[in]  s    实例，不可为空
 * @param[in]  idx  槽号 0/1
 * @param[out] buf  输出缓冲，不可为空
 * @param[in]  cap  缓冲容量，必须 >= 槽头记录的 len
 * @param[out] len  实际字节数，可为空
 * @return     int32_t AXK_OK 成功；AXK_ERROR 槽不可用、CRC 不符或缓冲不足
 * @note 这里**不解析运行文件格式**，只保证"字节完整且 CRC 对"；
 *       交给 VM 前还应调用 `axk_runfile_decode()` 做结构与语义校验。
 */
int32_t axk_slot_load(axk_slot_t *s, uint8_t idx, uint8_t *buf, uint32_t cap, uint32_t *len);

/**
 * @brief 开始写一个槽（会先把该槽头部擦掉，使其立即失效）
 *
 * @param[in,out] s   实例，不可为空
 * @param[in]     idx 目标槽号 0/1
 * @return        int32_t AXK_OK 成功；AXK_ERROR 参数非法、正在写、或擦除失败
 * @note 断电语义：从头被擦到 commit 之前的任何时刻掉电，该槽都不可用，
 *       当前程序仍在另一个槽里。
 */
int32_t axk_slot_write_begin(axk_slot_t *s, uint8_t idx);

/**
 * @brief 追加写入程序数据
 *
 * @param[in,out] s    实例，不可为空
 * @param[in]     data 数据，不可为空
 * @param[in]     len  字节数，> 0
 * @return        int32_t AXK_OK 成功；AXK_ERROR 未开始写、超长或写失败
 */
int32_t axk_slot_write_data(axk_slot_t *s, const uint8_t *data, uint32_t len);

/**
 * @brief 提交：回读校验 CRC，然后写槽头（state = PENDING）
 *
 * @param[in,out] s     实例，不可为空
 * @param[out]    out_idx 新槽号，可为空
 * @return        int32_t AXK_OK 成功；AXK_ERROR 未开始写、长度非法、回读 CRC 不符或写头失败
 * @note 提交成功后 active 指向新槽，旧槽保持 VALID 作为回滚目标。
 */
int32_t axk_slot_write_commit(axk_slot_t *s, uint8_t *out_idx);

/**
 * @brief 放弃本次写入（清掉写入状态，槽保持无效）
 *
 * @param[in,out] s 实例，不可为空
 * @return        int32_t AXK_OK
 */
int32_t axk_slot_write_abort(axk_slot_t *s);

/**
 * @brief 开机启动判定：取当前槽、累加尝试次数、必要时回滚
 *
 * @param[in,out] s   实例，不可为空
 * @param[out]    idx 选中的槽号，不可为空
 * @return        int32_t AXK_OK 选中一个槽；AXK_ERROR 两个槽都不可用
 * @note 规则：
 *       - VALID 槽直接可用；
 *       - PENDING 槽 tries 自增，超过 AXK_SLOT_MAX_TRIES 则标记 BAD 并切到另一个槽；
 *       - 回滚目标是"另一个槽里状态为 VALID 且 seq 较小者"，没有就返回 AXK_ERROR。
 */
int32_t axk_slot_boot(axk_slot_t *s, uint8_t *idx);

/**
 * @brief 确认当前程序可用（清 PENDING、清零 tries）
 *
 * @param[in,out] s 实例，不可为空
 * @return        int32_t AXK_OK 成功；AXK_ERROR 无当前槽或写头失败
 * @note 产品侧应在"自检 + DDCP 握手都通过"之后调用；这才是 A/B 槽的确认点。
 */
int32_t axk_slot_mark_good(axk_slot_t *s);

/**
 * @brief 读某个槽的状态（诊断用）
 *
 * @param[in]  s     实例，不可为空
 * @param[in]  idx   槽号 0/1
 * @param[out] state 状态，可为空
 * @param[out] seq   序号，可为空
 * @param[out] tries 尝试次数，可为空
 * @return     int32_t AXK_OK 成功；AXK_ERROR 参数非法
 */
int32_t axk_slot_info(const axk_slot_t *s, uint8_t idx, uint8_t *state, uint32_t *seq, uint8_t *tries);

/**
 * @brief 计算 CRC32（与运行文件 v2 同多项式），供调用方复用
 *
 * @param[in] p 数据，不可为空
 * @param[in] n 字节数
 * @return    uint32_t CRC32
 */
uint32_t axk_slot_crc32(const uint8_t *p, uint32_t n);

#endif /* AXK_SLOT_H */
