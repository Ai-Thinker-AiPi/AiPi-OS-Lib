/**
 * @file    axk_abi.h
 * @brief   ABI 守卫：核心库与平台/产品编译参数不一致时，在启动第一秒就失败
 * @author  Ai-Thinker AiPi 团队
 * @date    2026-12-08
 *
 * 背景：核心以 `.a` 交付，平台源码与产品代码在另一个工程里编译。两边的
 * `-fshort-enums`、`AXK_*_OPQ`、容量上限只要有一处不同，结构体布局就错位，
 * 表现是随机崩溃而不是编译错误。
 *
 * 用法（产品启动第一件事）：
 * @code
 *   if (axk_sys_abi_tag() != AXK_ABI_TAG) {
 *       LOG_E("axk ABI mismatch: core=%08x local=%08x", axk_sys_abi_tag(), AXK_ABI_TAG);
 *       for (;;) { }
 *   }
 * @endcode
 *
 * 铁律：公式与组成项一旦发布不得修改；要改必须同时发核心与平台源码的新版本，
 *       并写进 CHANGELOG。
 *
 * 2026-12-15（M7/G3，契约 v1.1）：初始常数 0x1A2B3C4D 改为 0x1A2B3C4E，并把 M5/M6 的
 *   共享结构体纳入组成项：axk_slot_t / axk_runfile_info_t / axk_link_t / axk_param_t /
 *   axk_state_t / axk_diag_ctx_t / axk_console_t / axk_logdump_t。它们的 sizeof 一变，
 *   核心库 tag 与消费侧本地 tag 必同步变化；`tests/test_abi.c` 钉住当前值（改了要一起更新）。
 *
 * 2026-12-15（V1c 契约 §A/§C，契约 v1.2）：常数 0x1A2B3C4E 改为 0x1A2B3C4F，并入
 *   axk_ddcp_event_t / axk_ddcp_event_ring_t / axk_ddcp_event_ring_stats_t 的 sizeof
 *   （事件 ring 容量宏 AXK_DDCP_EVENT_RING_CAP 改大同样会改 sizeof → tag 变）。
 *
 * 2026-12-16（V1d · DDCP v1.6.1 集成，契约 v1.4）：常数 0x1A2B3C50 改为 0x1A2B3C51。
 *   DDCP v1.6.1（原误记 v1.7.0）的 `axk_ddcp_tool_t` 再加 working_current：94 → 98 B（tools[8] +32 B → transport
 *   host 1664 B）；须重新编译。`tests/test_abi.c` 钉住新值 0xD2E4279D（host）。
 *
 * 2026-12-16（V1d · DDCP v1.6.2 集成，契约 v1.5）：常数 0x1A2B3C51 改为 0x1A2B3C52。
 *   v1.6.2 的 `axk_ddcp_tool_t` 追加 working_current_nc（填尾部填充字节，sizeof 仍 98 → 公式不变）。
 *   旧头编译的消费侧会把 NC 误读成 0 mA，属共享结构布局/语义变更，必须重编；host 钉住新值。
 *
 * 2026-12-17（V1d · DDCP v1.6.3 集成，契约 v1.6）：常数 0x1A2B3C52 改为 0x1A2B3C53，
 *   并纳入 v1.6.3 新增的 manifest/get 共享结构体 sizeof：axk_ddcp_manifest_field_t(144) /
 *   axk_ddcp_manifest_t(1200) / axk_ddcp_manifest_page_t(72) / axk_ddcp_manifest_iter_t(12)。
 *   原有 axk_ddcp_tool_t(98)/axk_ddcp_msg_t(164) 尺寸未变；旧头没有 manifest API，消费侧必须重编。
 *
 * 2026-12-16（V1d · DDCP v1.6 集成，契约 v1.3）：常数 0x1A2B3C4F 改为 0x1A2B3C50，并纳入
 *   sizeof(axk_ddcp_tool_t) / sizeof(axk_ddcp_msg_t)。
 *   DDCP v1.6 把 msg 100→164、tool 26→94（transport 的 tools[8] 跟着 +544 B），并有新字段；
 *   消费侧必须同时升 DDCP 头（v1.6.0）并重编，否则 tag 不等。`tests/test_abi.c` 钉住新值。
 *   注意**没有**把 sizeof(axk_ddcp_transport_t) 纳入公式：它含 OSAL 互斥/信号量对象，其对齐随
 *   端口不同（host Linux 1632 / host FreeRTOS E1 1808）→ 纳入会让同一钉住值在跨宿主测试失败；
 *   transport 尺寸变化由头文件版本一起编译发现（含 DDCP v1.6 头）。
 *
 * 2026-12-22（W2 后指令集扩展，契约 v1.7）：常数 0x1A2B3C53 改为 0x1A2B3C54，加入
 *   AXK_OP_CMP（opcode 0x09，arg 为比较方式）；旧 VM 会拒绝新 opcode，必须用新核/新头并重编。
 *   同时纳入 sizeof(axk_host_ctrl_t)；`tests/test_abi.c` 钉住 v1.7 值 0xDA9AEB44（host）。全部 `axk_instr_t` 布局不变。
 *
 * 2026-12-22 晚（v1.8）：把 13,615B report 暂存移出 axk_host_ctrl_t（改为调用方传入，优先 PSRAM）；
 *   sizeof(axk_host_ctrl_t) 15,608→2,008，ABI tag v1.7 0xDA9AEB44→v1.8 **0x9FFB3064**（host）。
 *   新增 `axk_host_ctrl_set_report_buffer()`；须用新核/新头并重编。
 *
 * 2026-12-23（v1.9）：host_ctrl 增加 state.report（state_report_fn/kind）字段；sizeof 2,008→2,024，
 *   ABI tag v1.8 0x9FFB3064→v1.9 **0x7A43AB54**（host）；新增 state 报告 API，须重编。
 *
 * 2026-12-24（v1.10，issue #4）：axk_cap_ref_t 追加 channel（26→27 B），axk_prog_t 随之增大；
 *   AXK-RUN v3 扩展能力引用表、VM 扩展能力回调带 op/通道与精确诊断码。ABI base 常量 →0x1A2B3C55；
 *   旧核/旧头不识别 runfile v3，消费侧必须整包替换重编。
 *
 * 2026-12-28（v1.11，issue #1/#2）：AXK-RUN v4（AXK_RUNFILE_VER_RULE=4）追加触发表 trig/trig_cnt；
 *   axk_vm_t 追加 now_ms/wake_ms/state（WAIT 挂起与时间基准），axk_prog_t 1894→1920 B、
 *   axk_vm_t 72→120 B、axk_host_ctrl_t 2056→2080 B（host）；指令集新增 WAIT(0x0A)/TIME(0x0B)。
 *   ABI base 常量 →0x1A2B3C56，并把 axk_trig_ref_t 与 AXK_TRIG_MAX 纳入公式；旧核不认 v4，
 *   消费侧必须整包替换头/库并重编。
 */
#ifndef AXK_ABI_H
#define AXK_ABI_H

#include <stdint.h>

#include <axk_config.h>   /* 端口配置：AXK_*_OPQ、AXK_MAX_*（由 AXK_CONFIG_DIR 提供；尖括号避免命中 axk/common/axk_config.h） */

#include "axk/common/axk_config.h"
#include "axk/execution/axk_cap.h"
#include "axk/execution/axk_prog.h"
#include "axk/execution/axk_vm.h"
#include "axk/execution/axk_runfile.h"
#include "axk/kernel/axk_osal.h"
#include "axk/comm/axk_link.h"
#include "axk/comm/axk_host_ctrl.h"
#include "axk/comm/axk_ddcp_event.h"
#include "axk/comm/axk_ddcp_transport.h"
#include "axk/service/axk_diag.h"
#include "axk/service/axk_param.h"
#include "axk/service/axk_state.h"
#include "axk/service/axk_slot.h"
#include "axk/packages/axk_console.h"
#include "axk/packages/axk_logdump.h"

/** @brief 混合函数：把每个组成项打散后再异或 */
#define AXK_ABI_MIX(v) ((uint32_t)((uint32_t)(v) * 2654435761u))

/**
 * @brief 本地 ABI 标记：核心库与产品侧用同一个公式计算，必须相等
 *
 * 组成项刻意包含“会因编译参数变化”的量：枚举尺寸（-fshort-enums）、
 * 静态对象尺寸（AXK_*_OPQ）、结构体尺寸（axk_prog_t / axk_vm_t / axk_cap_reg_t）
 * 与容量上限（AXK_MAX_*）。
 */
#define AXK_ABI_TAG                                                             \
    ((uint32_t)(0x1A2B3C56u                                                     \
                ^ AXK_ABI_MIX(sizeof(axk_mutex_t))                              \
                ^ AXK_ABI_MIX(sizeof(axk_sem_t))                                \
                ^ AXK_ABI_MIX(sizeof(axk_queue_t))                              \
                ^ AXK_ABI_MIX(sizeof(axk_timer_t))                              \
                ^ AXK_ABI_MIX(sizeof(axk_prog_t))                               \
                ^ AXK_ABI_MIX(sizeof(axk_trig_ref_t))                           \
                ^ AXK_ABI_MIX(sizeof(axk_vm_t))                                 \
                ^ AXK_ABI_MIX(sizeof(axk_cap_reg_t))                            \
                ^ AXK_ABI_MIX(sizeof(axk_diag_t))                               \
                ^ AXK_ABI_MIX(sizeof(axk_prio_t))                               \
                ^ AXK_ABI_MIX(AXK_PROG_VERSION)                                 \
                ^ AXK_ABI_MIX(AXK_IR_MAX)                                       \
                ^ AXK_ABI_MIX(AXK_STACK_MAX)                                    \
                ^ AXK_ABI_MIX(AXK_VAR_MAX)                                      \
                ^ AXK_ABI_MIX(AXK_PROG_CAP_MAX)                                 \
                ^ AXK_ABI_MIX(AXK_TRIG_MAX)                                     \
                ^ AXK_ABI_MIX(AXK_DESC_MAX)                                     \
                ^ AXK_ABI_MIX(AXK_CAP_NAME_LEN)                                 \
                ^ AXK_ABI_MIX(AXK_MUTEX_OPQ)                                    \
                ^ AXK_ABI_MIX(AXK_SEM_OPQ)                                      \
                ^ AXK_ABI_MIX(AXK_QUEUE_OPQ)                                    \
                ^ AXK_ABI_MIX(AXK_TIMER_OPQ)                                    \
                ^ AXK_ABI_MIX(AXK_MAX_TASKS)                                    \
                ^ AXK_ABI_MIX(AXK_MAX_QUEUES)                                   \
                ^ AXK_ABI_MIX(AXK_MAX_TIMERS)                                   \
                ^ AXK_ABI_MIX(sizeof(axk_slot_t))                               \
                ^ AXK_ABI_MIX(sizeof(axk_runfile_info_t))                       \
                ^ AXK_ABI_MIX(sizeof(axk_link_t))                               \
                ^ AXK_ABI_MIX(sizeof(axk_param_t))                              \
                ^ AXK_ABI_MIX(sizeof(axk_state_t))                              \
                ^ AXK_ABI_MIX(sizeof(axk_diag_ctx_t))                           \
                ^ AXK_ABI_MIX(sizeof(axk_console_t))                            \
                ^ AXK_ABI_MIX(sizeof(axk_logdump_t))                            \
                ^ AXK_ABI_MIX(sizeof(axk_ddcp_event_t))                         \
                ^ AXK_ABI_MIX(sizeof(axk_ddcp_event_ring_t))                    \
                ^ AXK_ABI_MIX(sizeof(axk_ddcp_event_ring_stats_t))              \
                ^ AXK_ABI_MIX(sizeof(axk_ddcp_tool_t))                          \
                ^ AXK_ABI_MIX(sizeof(axk_ddcp_msg_t))                           \
                ^ AXK_ABI_MIX(sizeof(axk_ddcp_manifest_field_t))                \
                ^ AXK_ABI_MIX(sizeof(axk_ddcp_manifest_t))                      \
                ^ AXK_ABI_MIX(sizeof(axk_ddcp_manifest_page_t))                 \
                ^ AXK_ABI_MIX(sizeof(axk_ddcp_manifest_iter_t))                 \
                ^ AXK_ABI_MIX(sizeof(axk_host_ctrl_t))                          \
                ^ AXK_ABI_MIX(AXK_QUEUE_ITEM_MAX)))

/**
 * @brief 取核心库编译时的 ABI 标记
 *
 * @return uint32_t 核心库标记；与 AXK_ABI_TAG 不等即判为不兼容
 */
uint32_t axk_sys_abi_tag(void);

/**
 * @brief 取核心库版本字符串（与 axk_config.h 的 AXK_VERSION_STRING 一致）
 *
 * @return const char * 不以空结尾以外的任何格式约定，仅用于日志
 */
const char *axk_sys_version(void);

#endif /* AXK_ABI_H */
