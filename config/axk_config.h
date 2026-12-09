/**
 * @file    axk_config.h
 * @brief   BL618DG · FreeRTOS · AP 核 —— 核心二进制制品的冻结配置
 * @author  Ai-Thinker AiPi 团队
 * @date    2026-12-08
 *
 * 用途：`AXK_DELIVERY=lib` 出包时用本目录作为 `AXK_CONFIG_DIR`。
 * 约束：
 *   - 本文件随制品发布，产品仓**不得**另备一份同名配置（配置漂移＝ABI 错位）；
 *   - AXK_*_OPQ 的变化会改变 axk_mutex_t 等结构体尺寸，必须同时重编产品侧，
 *     并由 axk_sys_abi_tag() 在启动期拦截；
 *   - 平台容量（任务/队列/定时器）必须与平台源码里的静态池一致。
 */

#ifndef AXK_USER_CONFIG_H
#define AXK_USER_CONFIG_H

/* ---------------- 静态对象尺寸（字节）----------------
 * 不变式：AXK_*_OPQ >= sizeof(目标 OS 原生对象) + 1（末字节留给状态字节）。
 * FreeRTOS StaticSemaphore_t = 80；取 88 既满足 +1，又保持 8 字节对齐垫。
 * queue/timer 走槽表，opq 里只放 3 字节句柄（slot + 16 位代际），96 足够。
 */
#define AXK_MUTEX_OPQ           88
#define AXK_SEM_OPQ             88
#define AXK_QUEUE_OPQ           96
#define AXK_TIMER_OPQ           96

/* ---------------- 平台静态池容量 ----------------
 * 轻档任务划分：T1 执行引擎、T2 算法、T3 插件通信、T4 上位机、T5 诊断。
 * 6 个槽给 1 个余量；单栈上限 4096 B（按任务实际需求向下取）。
 */
#define AXK_MAX_TASKS           6
#define AXK_TASK_STACK_BYTES    4096

#define AXK_MAX_QUEUES          8
#define AXK_QUEUE_DEPTH_MAX     8       /* 单队列最多 8 条 */
#define AXK_QUEUE_ITEM_MAX      64      /* 单条元素最大 64 B */

#define AXK_MAX_TIMERS          8

/* ---------------- 选择性编译开关（0 关闭，1 启用）----------------
 * 三项全开：事件集/邮箱/内存池属于交付的核心能力。
 * 作为静态库交付时它们会保留对 g_axk_osal 的引用，由产品侧平台源码解析。
 */
#define AXK_WITH_EVENT          1
#define AXK_WITH_MAILBOX        1
#define AXK_WITH_MEMPOOL        1

/* ---------------- 行为开关 ---------------- */
/* 日志级别：0 仅启动横幅 / 1 ERR / 2 WARN / 3 INFO / 4 DBG。
 * 由构建系统定义 AXK_CONFIG_LOG_LEVEL 注入（cmake -DAXK_LOG_LEVEL=n），
 * 不在此处写死——出货版与排障版共用同一份头文件。 */

#endif /* AXK_USER_CONFIG_H */
