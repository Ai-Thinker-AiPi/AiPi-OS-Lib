/**
 * @file    axk_cap.h
 * @brief   能力模型与能力注册表
 * @author  Ai-Thinker AiPi 团队
 * @date    2026-12-03
 *
 * 口径：运行时主键 = (plugin_id, cap_id)；name 只是别名，运行时只按主键查表。
 */
#ifndef AXK_CAP_H
#define AXK_CAP_H

#include <stdint.h>

#include "axk/common/axk_config.h"
#include "axk/common/axk_errcode.h"

/**
 * @brief 能力种类
 */
typedef enum axk_cap_kind {
    AXK_CAP_SENSOR      = 0,    /**< 感知类，只上报事件 */
    AXK_CAP_ACTUATOR    = 1,    /**< 执行类，接收命令 */
    AXK_CAP_INTERACTION = 2,    /**< 交互类：语音、灯语 */
    AXK_CAP_CONTROL     = 3,    /**< 控制类：电机、舵机 */
    AXK_CAP_COMPUTE     = 4     /**< 算法类：本地函数，不经 DDCP */
} axk_cap_kind_t;

/**
 * @brief 能力描述符：注册表条目
 */
typedef struct axk_cap_desc {
    uint8_t     plugin_id;                  /**< 插件编号，与 cap_id 组成运行主键 */
    uint8_t     cap_id;                     /**< 能力编号 */
    char        name[AXK_CAP_NAME_LEN];     /**< 别名，仅 DSL/AI/日志用 */
    uint8_t     kind;                       /**< 能力种类，见 axk_cap_kind */
    uint8_t     chan;                       /**< 所属通道：插件口序号或本地通道 */
    int16_t     min;                        /**< 取值下限 */
    int16_t     max;                        /**< 取值上限 */
    uint8_t     valid;                      /**< 1 有效，0 掉线失效 */
} axk_cap_desc_t;

/**
 * @brief 能力注册表：固定容量，条目数不超 AXK_DESC_MAX
 */
typedef struct axk_cap_reg {
    axk_cap_desc_t  desc[AXK_DESC_MAX];     /**< 能力条目 */
    uint16_t        cnt;                    /**< 有效条目数 */
} axk_cap_reg_t;

/**
 * @brief 按主键查找能力描述符
 *
 * @param[in]  reg      能力注册表，不可为空
 * @param[in]  plugin_id 插件编号
 * @param[in]  cap_id    能力编号
 * @return     const axk_cap_desc_t * 命中返回描述符指针，未命中或入口非法返回空
 * @note       运行时唯一查找入口；未实现，随 V1a 能力模块落地
 */
const axk_cap_desc_t *axk_cap_lookup_id(const axk_cap_reg_t *reg, uint8_t plugin_id, uint8_t cap_id);

/**
 * @brief 按主键调用能力
 *
 * @param[in]  reg      能力注册表，不可为空
 * @param[in]  plugin_id 插件编号
 * @param[in]  cap_id    能力编号
 * @param[in]  in        入参
 * @param[out] out       出参，不可为空
 * @return     int32_t   调用结果
 *              - AXK_OK: 调用成功
 *              - AXK_ERROR: 能力不存在或调用失败
 * @note       运行时唯一调用出口；未实现，随 V1a 能力模块落地
 */
int32_t axk_cap_invoke_id(axk_cap_reg_t *reg, uint8_t plugin_id, uint8_t cap_id, int16_t in, int16_t *out);

#endif /* AXK_CAP_H */
