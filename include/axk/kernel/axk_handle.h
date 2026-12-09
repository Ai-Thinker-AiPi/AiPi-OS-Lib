/**
 * @file    axk_handle.h
 * @brief   句柄编码常量（S4）
 * @author  Ai-Thinker AiPi 团队
 * @date    2026-12-06
 *
 * 编码：状态字节位于静态存储的**末字节**（原生对象须自起始 8 字节对齐，
 * 首字节方案不可实现）。0xA5 有效，0x00 已销毁。
 *
 * 有槽位表的对象（host 两 port 的 queue / timer）句柄布局：
 *   opq[0] = 槽号（AXK_HANDLE_SLOT_NONE 即 0xFF 保留为无效），
 *   opq[1] = 代际低 8 位，opq[2] = 代际高 8 位；
 *   判定时按 (opq[1] | (opq[2] << 8)) 还原 16 位代际整体比较。
 * 无槽位表的实现（sim 队列，其 opq 直接就是存储本身）不适用槽号与代际。
 *
 * 说明：这里只提供常量。三个 port 各自按上述布局读写字节，不共享函数，
 * 因为句柄存储位置依赖具体对象的 OPQ 尺寸，无法用统一签名表达。
 */
#ifndef AXK_HANDLE_H
#define AXK_HANDLE_H

/** @brief 有效标记 */
#define AXK_HANDLE_VALID        0xA5U

/** @brief 无效槽号（保留） */
#define AXK_HANDLE_SLOT_NONE    0xFFU

#endif /* AXK_HANDLE_H */
