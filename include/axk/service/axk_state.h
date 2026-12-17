/**
 * @file    axk_state.h
 * @brief   运行状态：IDLE/RUN/FAULT 状态机、迁移合法性表、A/B 双份恢复点（掉电恢复关机前状态）
 * @author  Ai-Thinker AiPi 团队
 * @date    2026-12-14
 *
 * 口径（契约见 docs/state-param-contract.md，v1.0）：
 *   - 状态只有 IDLE/RUN/FAULT，**没有 UPGRADE**（内核不做 OTA）；
 *   - 恢复点可持久化：`axk_state_commit` 把当前快照写盘（A/B 交替，与 param 同一镜像层）；
 *     `axk_state_init` 读到合法恢复点就**恢复成关机前的状态**，无合法恢复点才是 IDLE；
 *   - 开机后是否按 RUN 重新执行程序由产品的 T1 任务决定，内核只恢复状态值；
 *   - Flash 读/写/擦由消费仓实现，经 `axk_slot_io_t` 注入；单生产者、任务上下文调用。
 */
#ifndef AXK_STATE_H
#define AXK_STATE_H

#include <stdint.h>

#include "axk/common/axk_errcode.h"
#include "axk/service/axk_slot.h"

/** @brief 恢复点载荷字节数（= sizeof(axk_state_snap_t) 的落盘布局） */
#define AXK_STATE_PAYLOAD_BYTES  8U

/** @brief 当前载荷结构版本 */
#define AXK_STATE_SCHEMA_VER     1U

/**
 * @brief 运行状态
 */
typedef enum axk_state_phase {
    AXK_STATE_IDLE  = 0, /**< 空闲：未执行程序 */
    AXK_STATE_RUN   = 1, /**< 运行中：程序按周期执行 */
    AXK_STATE_FAULT = 2  /**< 故障：程序/自检失败 */
} axk_state_phase_t;

/**
 * @brief 状态快照（落盘载荷 = 以下字段按小端序列化的 8 字节）
 */
typedef struct axk_state_snap {
    uint8_t  phase;      /**< 当前状态，见 axk_state_phase_t */
    uint8_t  last_diag;  /**< 最近一次故障诊断码（axk_diag_t）；进入 FAULT 时记录 */
    uint16_t reserved;   /**< 保留 0 */
    uint32_t boot_ok;    /**< 连续正常启动/心跳计数（由消费仓更新） */
} axk_state_snap_t;

/**
 * @brief 状态模块配置
 */
typedef struct axk_state_cfg {
    uint32_t sector_bytes; /**< 每扇区字节数（≥ 24 + 8，对齐消费仓擦除粒度） */
} axk_state_cfg_t;

/**
 * @brief 状态模块实例（必须静态分配）
 */
typedef struct axk_state {
    axk_slot_io_t    io;           /**< 存储接口（消费仓实现） */
    axk_state_snap_t snap;         /**< 当前快照 */
    uint32_t         sector_bytes; /**< 每扇区字节数 */
    uint32_t         seq;          /**< 当前有效份序号 */
    uint8_t          active;       /**< 当前有效份 0=A 1=B，0xFF=无 */
    uint8_t          source;       /**< 0=DEFAULT 1=A 2=B */
    uint8_t          degraded;     /**< 1=有一份损坏 */
    uint8_t          dirty;        /**< 1=RAM 有未落盘改动 */
    uint8_t          initialized;  /**< 1=已初始化 */
} axk_state_t;

/**
 * @brief 初始化：扫描 A/B，恢复关机前状态；无合法恢复点则为 IDLE
 *
 * @param[out] st  实例，不可为空
 * @param[in]  io  存储接口，不可为空；read/write/erase 回调都要有
 * @param[in]  cfg 配置，不可为空
 * @return     int32_t AXK_OK 扫描完成（无合法份也算成功，状态为 IDLE、`source=0`）；
 *                     AXK_ERROR 参数非法（空指针或扇区太小）
 * @note io 读失败按该份无效处理并置 `degraded=1`，初始化仍返回 AXK_OK。
 */
int32_t axk_state_init(axk_state_t *st, const axk_slot_io_t *io, const axk_state_cfg_t *cfg);

/**
 * @brief 读状态快照（只读）
 *
 * @param[in]  st  实例，不可为空
 * @param[out] out 输出快照，不可为空
 * @return     int32_t AXK_OK 成功；AXK_ERROR 未初始化或参数为空
 */
int32_t axk_state_get(const axk_state_t *st, axk_state_snap_t *out);

/**
 * @brief 按迁移表请求状态迁移
 *
 * @param[in,out] st   实例，不可为空
 * @param[in]     to   目标状态（AXK_STATE_IDLE/RUN/FAULT）
 * @param[in]     diag 进入 FAULT 时记录到 last_diag；其它迁移忽略
 * @return        int32_t AXK_OK 成功（dirty=1）；AXK_ERROR 未初始化、目标非法或迁移不允许
 * @note 迁移表：IDLE→{RUN,FAULT}；RUN→{IDLE,FAULT}；FAULT→{IDLE}；自迁移与其余一律拒绝且不改状态。
 */
int32_t axk_state_transition(axk_state_t *st, uint8_t to, uint8_t diag);

/**
 * @brief 更新 boot_ok 计数（只改 RAM，需 commit）
 *
 * @param[in,out] st      实例，不可为空
 * @param[in]     boot_ok 新的计数
 * @return        int32_t AXK_OK 成功；AXK_ERROR 未初始化或参数为空
 */
int32_t axk_state_set_boot_ok(axk_state_t *st, uint32_t boot_ok);

/**
 * @brief 把当前快照落盘（仅 dirty 时才写；A/B 交替，写头为提交点）
 *
 * @param[in,out] st 实例，不可为空
 * @return        int32_t AXK_OK 成功或无需写；AXK_ERROR 失败（旧份仍有效，可重试）
 */
int32_t axk_state_commit(axk_state_t *st);

/**
 * @brief 读镜像来源与诊断状态
 *
 * @param[in]  st       实例，不可为空
 * @param[out] source   可为空；0=DEFAULT 1=A 2=B
 * @param[out] seq      可为空；当前有效份序号
 * @param[out] degraded 可为空；1=有一份损坏或探测读失败
 * @return     int32_t  AXK_OK 成功；AXK_ERROR 未初始化或参数为空
 */
int32_t axk_state_status(const axk_state_t *st, uint8_t *source, uint32_t *seq, uint8_t *degraded);

#endif /* AXK_STATE_H */
