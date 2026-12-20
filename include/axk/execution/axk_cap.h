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
    AXK_CAP_COMPUTE     = 4,    /**< 算法类：本地函数，不经 DDCP */
    AXK_CAP_KIND_UNKNOWN = 0xFF /**< v1.6：DDCP 元数据未声明 kind（不得当作 actuator 猜） */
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
 * @brief 向注册表登记一条能力描述符
 *
 * @param[in,out] reg   能力注册表，不可为空
 * @param[in]     desc  能力描述符，不可为空；按值复制进表
 * @return        int32_t 登记结果
 *              - AXK_OK: 登记成功
 *              - AXK_ERROR: 参数为空、表已满、主键重复、种类或取值区间越界、
 *                           别名在 AXK_CAP_NAME_LEN 内未以 '\0' 结尾、注册表计数被改坏
 * @note  注册表为静态定长表，容量上限 AXK_DESC_MAX，不动态分配；
 *        运行期主键 (plugin_id, cap_id) 必须唯一，重复登记一律拒绝且不改动表。
 */
int32_t axk_cap_reg_add(axk_cap_reg_t *reg, const axk_cap_desc_t *desc);

/**
 * @brief 按主键查找能力描述符
 *
 * @param[in]  reg      能力注册表，不可为空
 * @param[in]  plugin_id 插件编号
 * @param[in]  cap_id    能力编号
 * @return     const axk_cap_desc_t * 命中返回描述符指针，未命中或入口非法返回空
 * @note  运行时唯一查找入口；线性扫描，命中第一个主键相同的条目。
 *        valid 只表示能力在线状态，不参与查找过滤（掉线由调用方看 valid 判断）。
 */
const axk_cap_desc_t *axk_cap_lookup_id(const axk_cap_reg_t *reg, uint8_t plugin_id, uint8_t cap_id);

/**
 * @brief 注册表当前登记条数（枚举用；非法注册表/计数被改坏返回 0）
 *
 * @param[in] reg 能力注册表，可为空
 * @return    uint32_t 条目数（0..AXK_DESC_MAX）
 * @note V1c 契约 §A：只读、不改表；枚举顺序即登记顺序（稳定）。
 */
uint32_t axk_cap_reg_count(const axk_cap_reg_t *reg);

/**
 * @brief 按登记顺序取第 index 个条目（枚举用；与 valid 无关）
 *
 * @param[in] reg   能力注册表，可为空
 * @param[in] index 0..count-1
 * @return    const axk_cap_desc_t * 命中返回条目指针；为空/越界/计数非法返回空
 * @note V1c 契约 §A。返回的指针指向表内条目，生命周期随注册表。
 */
const axk_cap_desc_t *axk_cap_reg_at(const axk_cap_reg_t *reg, uint32_t index);

/**
 * @brief 按插件枚举：取该 plugin_id 的第 index 个条目（枚举该插件能力用）
 *
 * @param[in] reg       能力注册表，可为空
 * @param[in] plugin_id 插件编号
 * @param[in] index     该插件的第几个（0 起，按登记顺序）
 * @return    const axk_cap_desc_t * 命中返回条目指针；没有更多/非法返回空
 * @note V1c 契约 §A。只读；与 valid 无关。
 */
const axk_cap_desc_t *axk_cap_reg_at_plugin(const axk_cap_reg_t *reg, uint8_t plugin_id, uint32_t index);

/**
 * @brief 置一条能力的在线状态（valid 位）
 *
 * @param[in,out] reg       能力注册表，不可为空
 * @param[in]     plugin_id 插件编号
 * @param[in]     cap_id    能力编号
 * @param[in]     valid     0 = 掉线（调用将失败）、1 = 在线
 * @return        int32_t   AXK_OK 成功；AXK_ERROR 参数为空/valid 非 0-1/未找到/计数非法
 * @note V1c 契约 §A。内核不建任务、不判超时：由产品仓心跳节奏决定何时调本函数。
 *       lookup 不看 valid；`axk_cap_invoke_id()` 对 valid=0 返回 AXK_ERROR。
 */
int32_t axk_cap_set_valid(axk_cap_reg_t *reg, uint8_t plugin_id, uint8_t cap_id, uint8_t valid);

/**
 * @brief 按插件批量置在线状态（整个插件的所有条目一起置位）
 *
 * @param[in,out] reg       能力注册表，不可为空
 * @param[in]     plugin_id 插件编号
 * @param[in]     valid     0 = 掉线、1 = 在线
 * @return        int32_t   AXK_OK 成功；AXK_ERROR 参数为空/valid 非 0-1/计数非法/该插件没有条目
 * @note V1c 契约 §A。只改 valid 位，不改主键/别名/上下限。
 */
int32_t axk_cap_set_plugin_valid(axk_cap_reg_t *reg, uint8_t plugin_id, uint8_t valid);

/**
 * @brief 本地算法能力的实现函数
 *
 * @param[in]  in   入参
 * @param[out] out  出参，不可为空
 * @return     int32_t AXK_OK 成功；AXK_ERROR 失败
 */
typedef int32_t (*axk_cap_local_fn)(int16_t in, int16_t *out);

/**
 * @brief 远程能力调用出口（由运行时注入，执行层不感知具体协议）
 *
 * @param[in]  plugin_id 插件编号
 * @param[in]  cap_id    能力编号
 * @param[in]  in        入参
 * @param[out] out       出参，不可为空
 * @return     int32_t   AXK_OK 成功；AXK_ERROR 失败
 */
typedef int32_t (*axk_cap_remote_fn)(uint8_t plugin_id, uint8_t cap_id, int16_t in, int16_t *out);

/**
 * @brief 把本地算法能力绑定到主键（COMPUTE 类）
 *
 * @param[in] plugin_id 插件编号（本地能力约定用 0）
 * @param[in] cap_id    能力编号
 * @param[in] fn        实现函数，不可为空
 * @return    int32_t   AXK_OK 成功；AXK_ERROR 参数为空、主键重复或绑定表已满
 * @note  描述符里没有函数指针（改布局会破 ABI），所以本地算法走独立的静态绑定表；
 *        容量 `AXK_LOCAL_CAP_MAX`，不动态分配。
 */
int32_t axk_cap_bind_local(uint8_t plugin_id, uint8_t cap_id, axk_cap_local_fn fn);

/**
 * @brief 设置远程能力出口
 *
 * @param[in] fn 远程调用函数，可为空（为空表示不接远程链路）
 * @return    int32_t AXK_OK
 * @note  **执行层不直接依赖 DDCP**：这里只收一个函数指针，由运行时（产品侧或
 *        `axk_ddcp_transport_attach_cap()`）把地址填进来。这样执行器仍与协议解耦，
 *        换传输方式（串口/内部总线）不影响能力层。
 */
int32_t axk_cap_set_remote(axk_cap_remote_fn fn);

/**
 * @brief 按主键调用能力
 *
 * @param[in]  reg      能力注册表，不可为空
 * @param[in]  plugin_id 插件编号
 * @param[in]  cap_id   能力编号
 * @param[in]  in       入参
 * @param[out] out      出参，不可为空
 * @return     int32_t  调用结果
 *              - AXK_OK: 调用成功
 *              - AXK_ERROR: 参数为空、能力不存在、能力掉线（valid=0）、
 *                           COMPUTE 未绑定实现、远程未设传输层、或链路调用失败
 * @note  COMPUTE 走 `axk_cap_bind_local` 绑定的函数；其余走 `axk_ddcp_transport_call()`
 *        （一问一答 + 超时重发，超时取 `AXK_DDCP_TIMEOUT_MS`）。
 */
int32_t axk_cap_invoke_id(axk_cap_reg_t *reg, uint8_t plugin_id, uint8_t cap_id, int16_t in, int16_t *out);

#endif /* AXK_CAP_H */
