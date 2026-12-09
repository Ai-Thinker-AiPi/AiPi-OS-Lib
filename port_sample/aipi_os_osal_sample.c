/**
 * @file    aipi_os_osal_sample.c
 * @brief   OS 适配 g_axk_osal 的示例实现（31 个接口）
 *
 * 拷贝到外部仓后逐个填 TODO。FreeRTOS 上每个接口一般对应一个 xXxxStatic 调用，
 * 对象放在调用者给的 axk_*_t.opq 槽里（尺寸见 config/axk_config.h）。
 *
 * 铁律：
 *   - 中断上下文只调本表的 *_isr 后缀接口；
 *   - 所有对象静态创建，禁止动态分配；
 *   - 阻塞接口必须带超时，不得无限等待。
 */

#if defined(__has_include)
#  if !__has_include("axk/kernel/axk_osal.h")
#    error "找不到 axk/kernel/axk_osal.h：请把 AiPi-OS 制品的 include 目录加入头文件搜索路径（如 -I libs/axk/include）"
#  endif
#endif

#include "axk/kernel/axk_osal.h"

/* ===== 任务（5） ========================================================== */

static int32_t sample_task_create(axk_task_fn fn, void *arg, const char *name,
                                  uint32_t stack_bytes, uint32_t prio)
{
    (void)fn; (void)arg; (void)name; (void)stack_bytes; (void)prio;
    /* TODO: xTaskCreateStatic(fn, name, stack_bytes / sizeof(StackType_t), arg, prio, stack, &tcb) */
    return AXK_ERROR;
}

static void sample_task_delay(uint32_t ms)
{
    (void)ms;
    /* TODO: vTaskDelay(pdMS_TO_TICKS(ms)) */
}

static int32_t sample_task_delay_until(uint32_t ms_abs)
{
    (void)ms_abs;
    /* TODO: xTaskDelayUntil(&last, pdMS_TO_TICKS(ms_abs - last))；用于周期任务防漂移 */
    return AXK_ERROR;
}

static int32_t sample_task_prio_set(uint32_t prio)
{
    (void)prio;
    /* TODO: vTaskPrioritySet(NULL, prio) */
    return AXK_ERROR;
}

static int32_t sample_task_delete(void)
{
    /* TODO: vTaskDelete(NULL) */
    return AXK_ERROR;
}

/* ===== 时间（3） ========================================================== */

static uint32_t sample_now_ms(void)
{
    /* TODO: xTaskGetTickCount() * portTICK_PERIOD_MS */
    return 0U;
}

static uint64_t sample_now_us(void)
{
    /* TODO: 与 g_axk_port.now_us 同源，保证两表时间一致 */
    return 0U;
}

static uint32_t sample_tick_hz(void)
{
    /* TODO: configTICK_RATE_HZ */
    return 1000U;
}

/* ===== 互斥（4，须支持优先级继承） ======================================= */

static int32_t sample_mutex_create(axk_mutex_t *mutex, const char *name)
{
    (void)mutex; (void)name;
    /* TODO: xSemaphoreCreateRecursiveMutexStatic()，把 StaticSemaphore_t 放进 mutex->u.opq */
    return AXK_ERROR;
}

static int32_t sample_mutex_lock(axk_mutex_t *mutex, uint32_t to_ms)
{
    (void)mutex; (void)to_ms;
    /* TODO: xSemaphoreTakeRecursive()；超时返回 AXK_TIMEOUT */
    return AXK_ERROR;
}

static int32_t sample_mutex_unlock(axk_mutex_t *mutex)
{
    (void)mutex;
    return AXK_ERROR;
}

static int32_t sample_mutex_destroy(axk_mutex_t *mutex)
{
    (void)mutex;
    return AXK_ERROR;
}

/* ===== 信号量（5） ======================================================== */

static int32_t sample_sem_create(axk_sem_t *sem, uint32_t init, uint32_t max)
{
    (void)sem; (void)init; (void)max;
    /* TODO: xSemaphoreCreateCountingStatic(max, init) */
    return AXK_ERROR;
}

static int32_t sample_sem_take(axk_sem_t *sem, uint32_t to_ms)
{
    (void)sem; (void)to_ms;
    return AXK_ERROR;
}

static int32_t sample_sem_give(axk_sem_t *sem)
{
    (void)sem;
    return AXK_ERROR;
}

static int32_t sample_sem_give_isr(axk_sem_t *sem)
{
    (void)sem;
    /* TODO: xSemaphoreGiveFromISR() + portYIELD_FROM_ISR() */
    return AXK_ERROR;
}

static int32_t sample_sem_destroy(axk_sem_t *sem)
{
    (void)sem;
    return AXK_ERROR;
}

/* ===== 队列（5） ========================================================== */

static int32_t sample_queue_create(axk_queue_t *queue, uint32_t count, uint32_t item_size)
{
    (void)queue; (void)count; (void)item_size;
    /* TODO: xQueueCreateStatic(count, item_size, storage, &StaticQueue_t) */
    return AXK_ERROR;
}

static int32_t sample_queue_send(axk_queue_t *queue, const void *item)
{
    (void)queue; (void)item;
    return AXK_ERROR;
}

static int32_t sample_queue_recv(axk_queue_t *queue, void *item, uint32_t to_ms)
{
    (void)queue; (void)item; (void)to_ms;
    /* TODO: 超时返回 AXK_TIMEOUT，与"失败"区分开 */
    return AXK_ERROR;
}

static int32_t sample_queue_send_isr(axk_queue_t *queue, const void *item)
{
    (void)queue; (void)item;
    return AXK_ERROR;
}

static int32_t sample_queue_destroy(axk_queue_t *queue)
{
    (void)queue;
    /* 前置条件：无等待者；有等待者应返回 AXK_ERROR，不得强拆 */
    return AXK_ERROR;
}

/* ===== 定时器（5，回调内禁止做重活） ===================================== */

static int32_t sample_timer_create(axk_timer_t *timer, uint32_t ms, axk_timer_fn cb, void *arg)
{
    (void)timer; (void)ms; (void)cb; (void)arg;
    /* TODO: xTimerCreateStatic()，把 StaticTimer_t 放进 timer->u.opq */
    return AXK_ERROR;
}

static int32_t sample_timer_start(axk_timer_t *timer)
{
    (void)timer;
    return AXK_ERROR;
}

static int32_t sample_timer_stop(axk_timer_t *timer)
{
    (void)timer;
    return AXK_ERROR;
}

static int32_t sample_timer_change(axk_timer_t *timer, uint32_t ms)
{
    (void)timer; (void)ms;
    return AXK_ERROR;
}

static int32_t sample_timer_delete(axk_timer_t *timer)
{
    (void)timer;
    return AXK_ERROR;
}

/* ===== 临界区与诊断（4） ================================================== */

static void sample_enter_critical(void)
{
    /* TODO: taskENTER_CRITICAL()（轻档还需 + 保存中断状态，见 port 实现） */
}

static void sample_exit_critical(void)
{
    /* TODO: taskEXIT_CRITICAL() */
}

static int32_t sample_stack_check(const char *name)
{
    (void)name;
    /* TODO: uxTaskGetStackHighWaterMark() 小于阈值即返回 AXK_ERROR */
    return AXK_OK;
}

static void sample_wdg_feed(void)
{
    /* TODO: 喂硬件看门狗（周期任务调用） */
}

/* ===== 表 ================================================================= */

static const axk_osal_t g_sample_osal = {
    .task_create      = sample_task_create,
    .task_delay       = sample_task_delay,
    .task_delay_until = sample_task_delay_until,
    .task_prio_set    = sample_task_prio_set,
    .task_delete      = sample_task_delete,

    .now_ms           = sample_now_ms,
    .now_us           = sample_now_us,
    .tick_hz          = sample_tick_hz,

    .mutex_create     = sample_mutex_create,
    .mutex_lock       = sample_mutex_lock,
    .mutex_unlock     = sample_mutex_unlock,
    .mutex_destroy    = sample_mutex_destroy,

    .sem_create       = sample_sem_create,
    .sem_take         = sample_sem_take,
    .sem_give         = sample_sem_give,
    .sem_give_isr     = sample_sem_give_isr,
    .sem_destroy      = sample_sem_destroy,

    .queue_create     = sample_queue_create,
    .queue_send       = sample_queue_send,
    .queue_recv       = sample_queue_recv,
    .queue_send_isr   = sample_queue_send_isr,
    .queue_destroy    = sample_queue_destroy,

    .timer_create     = sample_timer_create,
    .timer_start      = sample_timer_start,
    .timer_stop       = sample_timer_stop,
    .timer_change     = sample_timer_change,
    .timer_delete     = sample_timer_delete,

    .enter_critical   = sample_enter_critical,
    .exit_critical    = sample_exit_critical,
    .stack_check      = sample_stack_check,
    .wdg_feed         = sample_wdg_feed,
};

/** @brief 全局 OSAL 表：外部仓提供这个名字即可被内核链接 */
const axk_osal_t *g_axk_osal = &g_sample_osal;
