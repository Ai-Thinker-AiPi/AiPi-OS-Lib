/**
 * @file    aipi_os_link_sample.c
 * @brief   上位机数据链路的后端样例：把 g_axk_port 的 chan_* 适配成 axk_link_ops_t
 * @author  Ai-Thinker AiPi 团队
 * @date    2026-12-14
 *
 * 用途：产品仓已经有 `g_axk_port`（9 函数）时，不用重写链路层，把这个适配器填上
 *       通道号就能直接用 `axk_link_*` 收发带校验的数据块。
 *
 * 谁该用什么：
 *   - **UART**：`chan_open(chan, baud)` + `chan_send/recv`，本样例直接可用；
 *   - **USB-CDC**：把 chan_* 实现成 CDC 的端点读写即可，本样例同样可用
 *     （CDC 没有"波特率"语义，baud 传 0）；
 *   - **WiFi(TCP)**：建议在传输层把 socket 收发的就绪/超时映射到 `recv` 的返回值
 *     （0 = 暂无数据），链路层不感知阻塞与非阻塞的差别；
 *   - **仿真桩**：open/close 返回 AXK_OK，recv 返回 0 即可。
 *
 * 注意：
 *   1. `axk_link_poll()` 假设 `recv` **非阻塞**：没有数据要立刻返回 0，不能阻塞等待，
 *      否则会把接收任务卡死在这里；
 *   2. 平台表没有"关闭通道"的函数：`close` 只在产品侧能真正关闭时实现，否则返回
 *      AXK_OK 并注释说明；
 *   3. ISR 不要把字节直接喂给 `axk_link_feed()`：ISR 只推自己的环形缓冲，
 *      由接收任务取走后调用 `axk_link_feed()`（见 axk_link.h 的线程模型）。
 */
#include <stddef.h>

#include "axk/comm/axk_link.h"
#include "axk/platform/axk_port.h"

/**
 * @brief 适配器上下文：一个逻辑通道 + 打开时用的波特率（虚拟通道可忽略）
 */
typedef struct axk_link_port_adapter {
    uint8_t  chan;      /**< 逻辑通道号，如 AXK_CHAN_HOST */
    uint32_t baud;      /**< 打开时传给 chan_open 的波特率 */
} axk_link_port_adapter_t;

/**
 * @brief 打开：转调 `g_axk_port->chan_open`
 *
 * @param[in] ctx 适配器上下文，不可为空
 * @return    int32_t AXK_OK 成功；AXK_ERROR 平台表或通道打开失败
 * @note 平台表没有 chan_close，所以"关闭"由产品侧按链路类型处理。
 */
static int32_t axk_link_port_open(void *ctx)
{
    axk_link_port_adapter_t *a = (axk_link_port_adapter_t *)ctx;

    if ((g_axk_port == NULL) || (g_axk_port->chan_open == NULL) || (a == NULL)) {
        return AXK_ERROR;
    }

    return (g_axk_port->chan_open(a->chan, a->baud) == AXK_OK) ? AXK_OK : AXK_ERROR;
}

/**
 * @brief 关闭：平台表无对应函数，视为成功
 *
 * @param[in] ctx 适配器上下文（未使用）
 * @return    int32_t 恒为 AXK_OK
 */
static int32_t axk_link_port_close(void *ctx)
{
    (void)ctx;

    return AXK_OK;
}

/**
 * @brief 发送：转调 `g_axk_port->chan_send`
 *
 * @param[in] ctx 适配器上下文，不可为空
 * @param[in] buf 字节缓冲，len > 0 时不可为空
 * @param[in] len 字节数
 * @return    int32_t 实际写入字节数（允许短写）；< 0 失败
 */
static int32_t axk_link_port_send(void *ctx, const uint8_t *buf, uint16_t len)
{
    axk_link_port_adapter_t *a = (axk_link_port_adapter_t *)ctx;

    if ((g_axk_port == NULL) || (g_axk_port->chan_send == NULL) || (a == NULL)) {
        return -1;
    }

    return g_axk_port->chan_send(a->chan, buf, len);
}

/**
 * @brief 接收：转调 `g_axk_port->chan_recv`
 *
 * @param[in]  ctx 适配器上下文，不可为空
 * @param[out] buf 目标缓冲，len > 0 时不可为空
 * @param[in]  len 最多读多少字节
 * @return     int32_t 实际读到字节数；0 = 暂无数据；< 0 失败
 * @note 必须保持非阻塞语义：`axk_link_poll()` 依赖"没数据就返回 0"。
 */
static int32_t axk_link_port_recv(void *ctx, uint8_t *buf, uint16_t len)
{
    axk_link_port_adapter_t *a = (axk_link_port_adapter_t *)ctx;

    if ((g_axk_port == NULL) || (g_axk_port->chan_recv == NULL) || (a == NULL)) {
        return -1;
    }

    return g_axk_port->chan_recv(a->chan, buf, len);
}

/** @brief 平台表适配出的链路后端契约 */
const axk_link_ops_t g_axk_link_port_ops = {
    .open  = axk_link_port_open,
    .close = axk_link_port_close,
    .send  = axk_link_port_send,
    .recv  = axk_link_port_recv,
};

/**
 * @brief 把链路实例绑到某个平台通道（一步到位）
 *
 * @param[in,out] l         链路实例，不可为空
 * @param[in]     adapter   适配器上下文，不可为空且必须在链路生命周期内有效
 * @param[in]     on_block  块回调，可为空
 * @param[in]     on_eot    EOT 回调，可为空
 * @param[in]     sink_ctx  回调上下文，可为空
 * @return        int32_t   AXK_OK 成功；AXK_ERROR 参数非法
 * @note  等价于 `axk_link_init(l, &g_axk_link_port_ops, adapter, ...)`，
 *        只是把适配器上下文一并交给调用方维护，避免产品侧再包一层。
 */
int32_t axk_link_bind_port(axk_link_t *l, axk_link_port_adapter_t *adapter,
                           axk_link_block_fn on_block, axk_link_eot_fn on_eot, void *sink_ctx)
{
    if (adapter == NULL) {
        return AXK_ERROR;
    }

    return axk_link_init(l, &g_axk_link_port_ops, adapter, on_block, on_eot, sink_ctx, NULL);
}
