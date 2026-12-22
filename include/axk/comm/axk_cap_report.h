/**
 * @file    axk_cap_report.h
 * @brief   插件发现 JSON 报告（V1d）：把 插件名/版本 + 能力清单（含元数据）写成一份可给主机显示的 JSON
 * @author  Ai-Thinker AiPi 团队
 * @date    2026-12-16
 *
 * 定位：USB-CDC 连接主机时，设备把当前「插件 + 能力」快照报给主机显示（主机只显示；用户自行在上位机编排自动化）。
 *   - 纯逻辑、无动态内存、不碰 OSAL；只读 `axk_ddcp_transport_t`（serverInfo + tools[] 元数据）与
 *     `axk_cap_reg_t`（能力清单/在线状态）；
 *   - 字段缺省 = 未知（不发该字段/发 null），**不猜默认值**；JSON 文本按 RFC 转义（引号/反斜杠/控制字符）；
 *   - 报告大小：先以 `out=NULL` 调一次取所需长度，再由调用方给缓冲写入（不在这里 malloc）。
 */
#ifndef AXK_CAP_REPORT_H
#define AXK_CAP_REPORT_H

#include <stdint.h>

#include "axk/common/axk_errcode.h"
#include "axk/comm/axk_ddcp_transport.h"
#include "axk/execution/axk_cap.h"

/** @brief 报告格式版本（`ver` 字段） */
#define AXK_CAP_REPORT_VER 1U

/**
 * @brief 生成插件发现报告 JSON（UTF-8，单行；不保证以换行结尾）
 *
 * 形状（键顺序固定）：
 * `{"type":"axk.cap.report","ver":1,"plugin":{"name":"<或 null>","version":"<或 null>"},"caps":[
 *   {"plugin_id":P,"cap_id":C,"name":"...","kind":"actuator","unit":"%","min":0,"max":100,
 *    "working_current":20,"desc":"...","valid":1}, ...],"count":N}`
 * 未知字段省略：kind 未知不发 `kind`；unit/min/max/working_current/desc 未知不发（元数据只来自 DDCP tools/list；
 * v1.6.1 起 `working_current` 为该能力正常工作时的标称电流，单位 mA、0..65535，与能力数值的 unit/min/max 独立；
 * v1.6.2 起该字段可为整数（mA）或字符串 `"NC"` = 不检测状态（与「未知=省略」「0 mA」区分）；
 * 数值与 `"NC"` 都来自 DDCP tools/list 的声明值，本模块不测量、不判阈值）；
 * 本地注册、无 DDCP 元数据的条目只有 id/name/kind（若已知）/valid）。
 *
 * @param[in]  tp      传输层实例，可为空（为空则 plugin 名字/版本写 null，元数据全缺）
 * @param[in]  reg     能力注册表，不可为空
 * @param[out] out     输出缓冲；**传 NULL 表示只计算长度**（不写）
 * @param[in]  cap     输出缓冲容量（含结尾零）；out == NULL 时忽略
 * @param[out] out_len 成功时=实际写入长度（不含 NUL）；out == NULL 时=所需长度（不含 NUL）；
 *                     容量不足时=所需长度。不可为空
 * @return     int32_t AXK_OK 成功；AXK_ERROR 参数非法或 out 容量不足
 * @note 调用方需按 `out_len+1` 给缓冲；最大约 AXK_DESC_MAX 条 × 最坏一条（name 23 B + desc 48 B +
 *       转义）≈ 十几 KB；实际产品通常只有 ≤8 条 DDCP 能力，buffer 几百~2 KB。
 *       系统不缓存整份报告；**建议产品侧用静态缓冲**（栈上不要放大数组）。
 */
int32_t axk_ddcp_cap_report_json(const axk_ddcp_transport_t *tp, const axk_cap_reg_t *reg,
                                 char *out, uint32_t cap, uint32_t *out_len);

/**
 * @brief 把静态 DDCP manifest 投影为固定 UI 模板所需的精简 display 对象
 *
 * @param[in]  manifest 已解析的 manifest（field_cnt 必须 1..AXK_DDCP_MANIFEST_FIELDS_MAX）
 * @param[out] out      输出缓冲；NULL 表示只计算长度
 * @param[in]  cap      容量（含结尾 NUL；out==NULL 时忽略）
 * @param[out] out_len  成功/容量不足时所需字节数（不含 NUL）
 * @return     int32_t  AXK_OK 成功；AXK_ERROR 参数非法/manifest 无效/容量不足
 *
 * 形状：`{"ver":1,"title":"...","fields":[{"key":"...","label":"...","cap":1,"arg":0,
 * "unit":"°C","scale":"0.01","precision":1,"options":[],"summary":true}, ...]}`。
 * 缺省已解析：has_summary=0→true、空 scale→"1"、has_precision=0 时省略 precision；
 * 最多 8 字段，输出按 UTF-8/JSON 转义。只含静态展示字段，不含动态值。
 */
int32_t axk_ddcp_display_json(const axk_ddcp_manifest_t *manifest, char *out, uint32_t cap,
                              uint32_t *out_len);

/**
 * @brief 生成带可选 display 的插件发现报告（推荐给 host-control capability.report 用）
 *
 * @param[in]  tp       传输层实例，可为空
 * @param[in]  reg      能力注册表，不可为空
 * @param[in]  manifest 已解析 manifest；NULL 或无效时省略 display、行为同 axk_ddcp_cap_report_json
 * @param[out] out      输出缓冲；NULL 表示只计算长度
 * @param[in]  cap      容量（含结尾 NUL）
 * @param[out] out_len  所需/实际字节数（不含 NUL）
 * @return     int32_t  AXK_OK 成功；AXK_ERROR 参数非法或容量不足
 * @note 在既有 `axk.cap.report` 顶层追加 `"display":{...}`，不新增 op/事件；产品侧把同一
 *       `axk_ddcp_manifest_t` 一起投影即可，避免主机单独拉 manifest。
 */
int32_t axk_ddcp_cap_report_json_with_display(const axk_ddcp_transport_t *tp, const axk_cap_reg_t *reg,
                                              const axk_ddcp_manifest_t *manifest,
                                              char *out, uint32_t cap, uint32_t *out_len);

#endif /* AXK_CAP_REPORT_H */
