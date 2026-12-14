/**
 * @file    axk_param.h
 * @brief   掉电保存参数：稳定键 id、默认值键表、A/B 双份镜像（CRC32 + 写序）、版本迁移回调
 * @author  Ai-Thinker AiPi 团队
 * @date    2026-12-14
 *
 * 口径（契约见 docs/state-param-contract.md，v1.0）：
 *   - **Flash 的读/写/擦由消费仓实现**，经 `axk_slot_io_t` 注入（直接复用 slot 的接口，
 *     不新增类型）；`ctx` 里放参数区基址，`off` 相对本参数区起点；
 *   - 内核负责镜像格式（24 字节头 + 载荷）、A/B 交替写序、CRC32、掉电半写判定、
 *     默认值回退、值模型（A 定长槽）与版本迁移流程（M1：内核检测 schema_ver 差异后
 *     调用消费仓提供的迁移回调）；
 *   - 实例含两份载荷缓冲（当前值 + 读/迁移暂存），约 1.2 KB，**必须静态分配**；
 *   - 单生产者：所有 API 与 io 回调只在任务上下文调用，内核不加锁。
 */
#ifndef AXK_PARAM_H
#define AXK_PARAM_H

#include <stdint.h>

#include "axk/common/axk_errcode.h"
#include "axk/service/axk_slot.h"

/** @brief 最大键数（编译期容量，不动态分配） */
#define AXK_PARAM_MAX_KEYS     16U

/** @brief 单值最大字节数 */
#define AXK_PARAM_VAL_MAX      32U

/** @brief 每条载荷条目字节数：key(2) + len(1) + reserved(1) + value(VAL_MAX) */
#define AXK_PARAM_ENTRY_BYTES  (4U + AXK_PARAM_VAL_MAX)

/** @brief 载荷上限：最大键数 × 每条字节数 = 576 */
#define AXK_PARAM_PAYLOAD_MAX  (AXK_PARAM_MAX_KEYS * AXK_PARAM_ENTRY_BYTES)

/** @brief 当前载荷结构版本（schema_ver 缺省值） */
#define AXK_PARAM_SCHEMA_VER   1U

/**
 * @brief 一个参数键的默认值定义（消费仓的静态表）
 */
typedef struct axk_param_key {
    uint16_t       key; /**< 稳定键 id（写入镜像后永不复用） */
    uint16_t       len; /**< 值长度（字节），≤ AXK_PARAM_VAL_MAX */
    const uint8_t *def; /**< 默认值（len 字节）；可为空表示全 0 */
} axk_param_key_t;

/**
 * @brief 版本迁移回调（消费仓实现，M1）
 *
 * @param[in]  from_ver    镜像里的旧 schema_ver（≠ 当前版本）
 * @param[in]  old_payload 旧载荷（已通过 CRC32 校验），不可为空
 * @param[in]  old_len     旧载荷字节数
 * @param[out] out_payload 输出缓冲（内核提供），不可为空
 * @param[in]  out_cap     输出缓冲容量（= 当前 nkeys × 36）
 * @param[out] out_len     实际输出字节数，不可为空；必须等于 out_cap
 * @return     int32_t     AXK_OK 迁移成功；其它值 = 失败（该份视为无效，回退另一份或默认值）
 * @note 输出必须满足当前键表顺序与长度（内核会逐条校验）；不修改旧镜像。
 */
typedef int32_t (*axk_param_migrate_fn)(uint16_t from_ver, const uint8_t *old_payload,
                                        uint32_t old_len, uint8_t *out_payload,
                                        uint32_t out_cap, uint32_t *out_len);

/**
 * @brief 参数模块配置（消费仓传入）
 */
typedef struct axk_param_cfg {
    const axk_param_key_t *keys;         /**< 默认值键表，不可为空；生命周期须长于实例 */
    uint32_t               nkeys;        /**< 键数，1..AXK_PARAM_MAX_KEYS */
    uint32_t               sector_bytes; /**< 每扇区字节数（≥ 24 + nkeys × 36；对齐擦除粒度） */
    uint16_t               schema_ver;   /**< 当前载荷结构版本；0 表示用 AXK_PARAM_SCHEMA_VER */
    uint16_t               reserved;     /**< 保留，填 0 */
    axk_param_migrate_fn   migrate;      /**< 版本迁移回调，可为空（为空时版本不符按无效处理） */
} axk_param_cfg_t;

/**
 * @brief 参数模块实例（必须静态分配）
 */
typedef struct axk_param {
    axk_slot_io_t          io;                    /**< 存储接口（消费仓实现） */
    const axk_param_key_t *keys;                  /**< 键表（借用 cfg 的指针） */
    uint32_t               nkeys;                 /**< 键数 */
    uint32_t               sector_bytes;          /**< 每扇区字节数 */
    uint16_t               schema_ver;            /**< 当前载荷结构版本 */
    axk_param_migrate_fn   migrate;               /**< 迁移回调（可为空） */
    uint8_t                payload[AXK_PARAM_PAYLOAD_MAX]; /**< 当前值（规范载荷布局） */
    uint8_t                scratch[AXK_PARAM_PAYLOAD_MAX]; /**< 读/迁移/默认值暂存 */
    uint32_t               seq;                   /**< 当前有效份的序号 */
    uint8_t                active;                /**< 当前有效份 0=A 1=B，0xFF=无 */
    uint8_t                source;                /**< 0=DEFAULT 1=A 2=B */
    uint8_t                degraded;              /**< 1=有一份损坏 */
    uint8_t                dirty;                 /**< 1=RAM 有未落盘改动 */
    uint8_t                initialized;           /**< 1=已初始化 */
} axk_param_t;

/**
 * @brief 初始化：扫描 A/B，取最新合法份加载；无合法份用默认值
 *
 * @param[out] p   实例，不可为空
 * @param[in]  io  存储接口，不可为空；read/write/erase 回调都要有
 * @param[in]  cfg 配置，不可为空
 * @return     int32_t AXK_OK 扫描完成（无合法份也算成功，`source=0` 用默认值）；
 *                     AXK_ERROR 参数非法（空指针、nkeys 越界、键表重复/超长、扇区太小）
 * @note io 读失败按"该份无效"处理并置 `degraded=1`，初始化本身仍返回 AXK_OK，
 *       保证开机总有一个可用的 RAM 状态；启动日志可看 `axk_param_status()`。
 */
int32_t axk_param_init(axk_param_t *p, const axk_slot_io_t *io, const axk_param_cfg_t *cfg);

/**
 * @brief 读参数值（只读 RAM 副本，不落盘）
 *
 * @param[in]  p       实例，不可为空
 * @param[in]  key     键 id
 * @param[out] out     输出缓冲，不可为空
 * @param[in]  cap     缓冲容量，必须 ≥ 该键值长度
 * @param[out] out_len 可为空；输出该键值长度
 * @return     int32_t AXK_OK 成功；AXK_ERROR 未初始化、未知键、缓冲不足或参数为空
 */
int32_t axk_param_get(const axk_param_t *p, uint16_t key, void *out, uint32_t cap, uint32_t *out_len);

/**
 * @brief 写参数值（只改 RAM 副本，不落盘；需调用 axk_param_commit 才写入 Flash）
 *
 * @param[in,out] p   实例，不可为空
 * @param[in]     key 键 id
 * @param[in]     val 新值，len > 0 时不可为空
 * @param[in]     len 值长度，必须等于键表里该键的长度
 * @return        int32_t AXK_OK 成功（值相同则不变 dirty）；AXK_ERROR 未初始化/未知键/长度不符
 * @note 值语义由消费仓自己解释，内核不校验。
 */
int32_t axk_param_set(axk_param_t *p, uint16_t key, const void *val, uint32_t len);

/**
 * @brief 把 RAM 副本落盘（仅 dirty 时才写；A/B 交替，写头为提交点）
 *
 * @param[in,out] p 实例，不可为空
 * @return        int32_t AXK_OK 成功或无需写；AXK_ERROR 失败（旧份仍有效，RAM 值不变，可重试）
 * @note 需要约 32 字节栈（回读比对用分块缓冲）。
 */
int32_t axk_param_commit(axk_param_t *p);

/**
 * @brief 把 RAM 值恢复为默认值（不落盘，需 commit）
 *
 * @param[in,out] p 实例，不可为空
 * @return        int32_t AXK_OK 成功；AXK_ERROR 未初始化或参数为空
 */
int32_t axk_param_reset_defaults(axk_param_t *p);

/**
 * @brief 恢复出厂：擦除 A/B 两个扇区并把 RAM 值置为默认值
 *
 * @param[in,out] p 实例，不可为空
 * @return        int32_t AXK_OK 成功；AXK_ERROR 未初始化或擦除失败（RAM 状态不变）
 */
int32_t axk_param_factory_reset(axk_param_t *p);

/**
 * @brief 读镜像来源与诊断状态
 *
 * @param[in]  p        实例，不可为空
 * @param[out] source   可为空；0=DEFAULT 1=A 2=B
 * @param[out] seq      可为空；当前有效份序号
 * @param[out] degraded 可为空；1=有一份损坏或探测读失败
 * @return     int32_t  AXK_OK 成功；AXK_ERROR 未初始化或参数为空
 */
int32_t axk_param_status(const axk_param_t *p, uint8_t *source, uint32_t *seq, uint8_t *degraded);

#endif /* AXK_PARAM_H */
