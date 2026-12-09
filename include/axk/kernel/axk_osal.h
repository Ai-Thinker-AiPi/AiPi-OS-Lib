/**
 * @file    axk_osal.h
 * @brief   OS 抽象层：31 个接口，运行时只认这张表
 * @author  Ai-Thinker AiPi 团队
 * @date    2026-12-03
 *
 * 口径：上层只调 OSAL 与 BSP 宏；换 OS 只换实现，换芯片只换 BSP 与驱动。
 */
#ifndef AXK_OSAL_H
#define AXK_OSAL_H

#include <stdint.h>

#include <axk_config.h>   /* 端口配置必须先于下面的默认值：OPQ 尺寸决定结构体布局 */

#include "axk/common/axk_errcode.h"

/** @brief 互斥对象静态存储尺寸：按 OS 架构 §2.5 取上限，由 port 覆写 */
#ifndef AXK_MUTEX_OPQ
#define AXK_MUTEX_OPQ       80
#endif

/** @brief 信号量静态存储尺寸，由 port 覆写 */
#ifndef AXK_SEM_OPQ
#define AXK_SEM_OPQ         80
#endif

/** @brief 队列静态存储尺寸，由 port 覆写 */
#ifndef AXK_QUEUE_OPQ
#define AXK_QUEUE_OPQ       96
#endif

/** @brief 定时器静态存储尺寸，由 port 覆写 */
#ifndef AXK_TIMER_OPQ
#define AXK_TIMER_OPQ       96
#endif

/*
 * ─────────────────────────────────────────────────────────────────────────
 * 语义条款（S1–S8）。三个 port 必须逐条对齐；新增 port 前先按本表自查。
 * 接口签名本身不构成契约，下列条款才是"同一段调用换平台行为不变"的依据。
 * ─────────────────────────────────────────────────────────────────────────
 * S1 返回值：成功 AXK_OK；失败 AXK_ERROR；只有超时类接口可返回 AXK_TIMEOUT。
 * S2 超时：单位毫秒；to_ms == 0 表示不等待、立即返回，且不得推进时间。
 *      带超时接口在条件不满足时"等待失败"的时间必须真实流逝：返回 AXK_TIMEOUT
 *      之前须让时钟前进 to_ms 毫秒；仿真 port 同样必须推进虚拟时钟，并让等待
 *      期间到期的定时器回调执行。超时必须返回 AXK_TIMEOUT。
 * S3 可重入：mutex 必须支持同线程重复加锁（递归）；enter_critical 必须可嵌套。
 * S4 句柄与失效判定（统一编码，三个 port 必须逐字实现）：
 *      a) 布局：状态字节放在 opq 的**末字节**（非首字节）。
 *         原因：CRITICAL_SECTION 与 pthread_mutex_t 要求自对象起始且 8 字节对齐，
 *         首字节方案实测不可实现（opq+2 的模 8 余数为 2，RISC-V/ARM 会异常）。
 *         由此得到不变式：AXK_*_OPQ >= sizeof(原生对象) + 1。
 *         状态值：0xA5 有效；0x00 已销毁。destroy 后立即清零。
 *      b) 有槽位表的对象（queue / timer）：句柄占 3 个字节——
 *         opq[0] = 槽号，opq[1] = 代际低 8 位，opq[2] = 代际高 8 位；
 *         判定时按 (opq[1] | (opq[2] << 8)) 还原完整 **16 位**代际再与槽表比较，
 *         禁止只比较低 8 位。槽位复用时代际自增，代际不匹配即视为过期句柄。
 *         由此不变式：有槽表的 AXK_QUEUE_OPQ / AXK_TIMER_OPQ >= 3。
 *         代际计数器类型为 uint16_t，回绕上界**按复用次数计**为 65536：
 *         同一槽复用 65536 次（含首次创建共 65537 次 create）后旧句柄理论上可再次命中；
 *         实测第 65535 次复用不命中、第 65536 次复用首次命中（即第 65537 次 create）；
 *         8 位实现同理为第 256 次复用（第 257 次 create 时首次命中）；
 *         超出该上界的安全性不在 S4 保证范围内，属条款明确接受的上界。
 *      c) 槽号 0xFF 保留为“无效”，不得分配给真实对象；无槽表实现（sim 队列）豁免 S4b。
 *      d) 任何接口收到无效句柄一律返回 AXK_ERROR；禁止返回成功或静默忽略。
 *      e) 重复 destroy 必须返回 AXK_ERROR（三 port 均已实现）。
 *      f) 理由：曾出现“销毁后仍可加锁”导致 Windows 访问违例 0xC0000005，
 *         以及“旧句柄销毁新对象”。状态字节是这两类缺陷的共同根因。
 * S5 前置条件（违反属调用方错误，实现应检测并返回 AXK_ERROR）：
 *      a) queue_destroy：不得存在阻塞在 send/recv 的等待者（单线程 sim 无等待者，本条 N/A）；
 *      b) task_delete：只能由目标线程自身调用；
 *      c) timer_stop / timer_delete：不得在定时器回调内对自身调用。
 * S6 资源归属：*_create 失败不得占用槽位或泄漏资源；*_destroy 成功后才允许复用槽位，
 *      且必须真正释放原生资源（Windows 的 DeleteCriticalSection、Linux 的
 *      pthread_mutex_destroy 等），不得以"保留原生资源"规避释放；destroy 之后
 *      所有接口必须返回 AXK_ERROR，且不得再访问已释放的原生对象。
 * S7 上下文：*_isr 与 enter_critical 仅限中断或高优先级抢占上下文（仅中断型 OS 适用；
 *            host/sim 上 *_isr 与普通调用等价，不做上下文检查）；
 * S8 时间：now_us 为 64 位单调递增、不得回绕；now_ms 允许回绕，调用方以差值计算。
 * ─────────────────────────────────────────────────────────────────────────
 */

/*** @brief 优先级档位，由 port 映射到具体数值
 */
typedef enum axk_prio {
    AXK_PRIO_IDLE = 0,      /**< 后台：日志、诊断 */
    AXK_PRIO_LOW,           /**< 通信：上位机/网络 */
    AXK_PRIO_NORM,          /**< 算法：compute */
    AXK_PRIO_HIGH,          /**< 执行引擎、插件通信 */
    AXK_PRIO_RT             /**< 保留：需要抢占的短任务 */
} axk_prio_t;

/** @brief 互斥对象静态存储：联合体保证 8 字节对齐，可直接强转为 OS 原生对象 */
typedef struct axk_mutex { union { uint8_t opq[AXK_MUTEX_OPQ]; uint64_t align_u64; } u; } axk_mutex_t;

/** @brief 信号量静态存储 */
typedef struct axk_sem { union { uint8_t opq[AXK_SEM_OPQ]; uint64_t align_u64; } u; } axk_sem_t;

/** @brief 队列静态存储 */
typedef struct axk_queue { union { uint8_t opq[AXK_QUEUE_OPQ]; uint64_t align_u64; } u; } axk_queue_t;

/** @brief 定时器静态存储 */
typedef struct axk_timer { union { uint8_t opq[AXK_TIMER_OPQ]; uint64_t align_u64; } u; } axk_timer_t;

/** @brief 任务入口函数原型 */
typedef int32_t (*axk_task_fn)(void *arg);

/** @brief 定时器回调原型 */
typedef void (*axk_timer_fn)(void *arg);

/**
 * @brief OSAL 接口表：任务 5、时间 3、互斥 4、信号量 5、队列 5、定时器 5、临界与诊断 4（共 31）
 */
typedef struct axk_osal {
    /* 任务 */
    int32_t  (*task_create)(axk_task_fn fn, void *arg, const char *name, uint32_t stack_bytes, uint32_t prio);
    void     (*task_delay)(uint32_t ms);
    int32_t  (*task_delay_until)(uint32_t ms_abs);
    int32_t  (*task_prio_set)(uint32_t prio);
    int32_t  (*task_delete)(void);

    /* 时间 */
    uint32_t (*now_ms)(void);
    uint64_t (*now_us)(void);
    uint32_t (*tick_hz)(void);

    /* 互斥 */
    int32_t  (*mutex_create)(axk_mutex_t *mutex, const char *name);
    int32_t  (*mutex_lock)(axk_mutex_t *mutex, uint32_t to_ms);
    int32_t  (*mutex_unlock)(axk_mutex_t *mutex);
    int32_t  (*mutex_destroy)(axk_mutex_t *mutex);

    /* 信号量 */
    int32_t  (*sem_create)(axk_sem_t *sem, uint32_t init, uint32_t max);
    int32_t  (*sem_take)(axk_sem_t *sem, uint32_t to_ms);
    int32_t  (*sem_give)(axk_sem_t *sem);
    int32_t  (*sem_give_isr)(axk_sem_t *sem);
    int32_t  (*sem_destroy)(axk_sem_t *sem);

    /* 队列 */
    int32_t  (*queue_create)(axk_queue_t *queue, uint32_t count, uint32_t item_size);
    int32_t  (*queue_send)(axk_queue_t *queue, const void *item);
    int32_t  (*queue_recv)(axk_queue_t *queue, void *item, uint32_t to_ms);
    int32_t  (*queue_send_isr)(axk_queue_t *queue, const void *item);
    /**
     * @brief 销毁队列
     * @note  前置条件：调用方必须保证没有线程阻塞在该队列的 send/recv 上。
     *        存在等待者时实现应返回 AXK_ERROR，不得强行回收槽位。
     */
    int32_t  (*queue_destroy)(axk_queue_t *queue);

    /* 定时器 */
    int32_t  (*timer_create)(axk_timer_t *timer, uint32_t ms, axk_timer_fn cb, void *arg);
    int32_t  (*timer_start)(axk_timer_t *timer);
    int32_t  (*timer_stop)(axk_timer_t *timer);
    int32_t  (*timer_change)(axk_timer_t *timer, uint32_t ms);
    int32_t  (*timer_delete)(axk_timer_t *timer);

    /* 临界区与诊断 */
    void     (*enter_critical)(void);
    void     (*exit_critical)(void);
    int32_t  (*stack_check)(const char *name);
    void     (*wdg_feed)(void);
} axk_osal_t;

/** @brief 全局 OSAL 表，由 port 提供 */
extern const axk_osal_t *g_axk_osal;

#endif /* AXK_OSAL_H */
