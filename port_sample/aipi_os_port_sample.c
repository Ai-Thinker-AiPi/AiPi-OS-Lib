/**
 * @file    aipi_os_port_sample.c
 * @brief   平台契约 g_axk_port 的示例实现（9 个函数）
 *
 * 拷贝到外部仓后逐个填 TODO。返回值语义：AXK_OK / AXK_ERROR / AXK_TIMEOUT。
 */

#if defined(__has_include)
#  if !__has_include("axk/platform/axk_port.h")
#    error "找不到 axk/platform/axk_port.h：请把 AiPi-OS 制品的 include 目录加入头文件搜索路径（如 -I libs/axk/include）"
#  endif
#endif

#include "axk/platform/axk_port.h"

/* --- 1/9 单调时钟（微秒） ------------------------------------------------- */
static uint64_t sample_now_us(void)
{
    /* TODO: 例：bflb_mtimer_get_time_us() */
    return 0U;
}

/* --- 2/9 日志输出（实现方负责换行） -------------------------------------- */
static void sample_log_write(axk_log_level_t level, const char *text)
{
    (void)level;
    (void)text;
    /* TODO: 例：printf("[%d] %s\r\n", (int)level, text); */
}

/* --- 3/9 打开通道 --------------------------------------------------------- */
static int32_t sample_chan_open(uint8_t chan, uint32_t baud)
{
    (void)chan;
    (void)baud;
    /* TODO: AXK_CHAN_HOST = USB CDC，AXK_CHAN_PLUGIN = UART，AXK_CHAN_LOG = 调试口 */
    return AXK_ERROR;
}

/* --- 4/9 通道发送 --------------------------------------------------------- */
static int32_t sample_chan_send(uint8_t chan, const uint8_t *buf, uint16_t len)
{
    (void)chan;
    (void)buf;
    (void)len;
    return AXK_ERROR;
}

/* --- 5/9 通道接收（非阻塞，返回实际字节数） ------------------------------- */
static int32_t sample_chan_recv(uint8_t chan, uint8_t *buf, uint16_t len)
{
    (void)chan;
    (void)buf;
    (void)len;
    return 0;
}

/* --- 6/9 Flash 读 --------------------------------------------------------- */
static int32_t sample_flash_read(uint32_t addr, void *buf, uint32_t len)
{
    (void)addr;
    (void)buf;
    (void)len;
    return AXK_ERROR;
}

/* --- 7/9 Flash 写（返回值必须反映真实落盘结果） --------------------------- */
static int32_t sample_flash_write(uint32_t addr, const void *buf, uint32_t len)
{
    (void)addr;
    (void)buf;
    (void)len;
    return AXK_ERROR;
}

/* --- 8/9 Flash 擦除 ------------------------------------------------------- */
static int32_t sample_flash_erase(uint32_t addr, uint32_t len)
{
    (void)addr;
    (void)len;
    return AXK_ERROR;
}

/* --- 9/9 软复位 ----------------------------------------------------------- */
static void sample_reset(void)
{
    /* TODO: 例：bflb_soc_reboot() */
}

/* --- 表 ------------------------------------------------------------------- */
static const axk_port_t g_sample_port = {
    .now_us      = sample_now_us,
    .log_write   = sample_log_write,
    .chan_open   = sample_chan_open,
    .chan_send   = sample_chan_send,
    .chan_recv   = sample_chan_recv,
    .flash_read  = sample_flash_read,
    .flash_write = sample_flash_write,
    .flash_erase = sample_flash_erase,
    .reset       = sample_reset,
};

/** @brief 全局平台表：外部仓提供这个名字即可被内核链接 */
const axk_port_t *g_axk_port = &g_sample_port;
