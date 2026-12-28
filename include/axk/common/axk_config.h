/**
 * @file    axk_config.h
 * @brief   系统容量上限与版本号；全部静态定长，运行期不做动态分配
 * @author  Ai-Thinker AiPi 团队
 * @date    2026-12-03
 */
#ifndef AXK_CONFIG_H
#define AXK_CONFIG_H

/** @brief 系统版本：主 */
#define AXK_VERSION_MAJOR       0

/** @brief 系统版本：次 */
#define AXK_VERSION_MINOR       1

/** @brief 系统版本：修订 */
#define AXK_VERSION_PATCH       0

/** @brief 系统版本字符串，与 git tag 对应 */
#define AXK_VERSION_STRING      "0.1.0-dev"

/** @brief 运行文件格式版本 */
#define AXK_PROG_VERSION        1

/** @brief 运行文件格式版本：v1 = 无完整性校验（历史） */
#define AXK_RUNFILE_VER_LEGACY  1
/** @brief 运行文件格式版本：v2 = 末尾附 4 字节 CRC32（大端，覆盖其前所有字节） */
#define AXK_RUNFILE_VER_CRC     2
/** @brief 运行文件格式版本：v3 = v2 + 能力引用表携带通道绑定（4 元素/条） */
#define AXK_RUNFILE_VER_CHANNEL 3
/** @brief 运行文件格式版本：v4 = v3 + 跨周期状态/非阻塞 WAIT/时间指令/触发描述（"trig" 键） */
#define AXK_RUNFILE_VER_RULE    4
/** @brief v2 尾部 CRC 长度 */
#define AXK_RUNFILE_CRC_LEN     4U

/** @brief 单程序最大指令条数 */
#define AXK_IR_MAX              256

/** @brief 求值栈深度 */
#define AXK_STACK_MAX           16

/** @brief 变量槽个数 */
#define AXK_VAR_MAX             32

/** @brief 单程序能力引用表容量 */
#define AXK_PROG_CAP_MAX        32

/** @brief v4 单程序事件触发表容量（每条 [plugin_id, cap_id, channel]） */
#define AXK_TRIG_MAX            8

/** @brief 运行时能力注册表容量 */
#define AXK_DESC_MAX            64

/** @brief 能力名长度（含结尾零），仅用于诊断与日志 */
#define AXK_CAP_NAME_LEN        24

/** @brief 本地算法能力绑定表容量（COMPUTE 类，函数指针不进描述符） */
#define AXK_LOCAL_CAP_MAX       8

/** @brief 运行文件字节数上限：解码入口只接受不超过本值的输入 */
#define AXK_RUNFILE_MAX         4096U

/** @brief 单次执行的指令步数上限，防止死循环占死 CPU */
#define AXK_VM_MAX_STEPS        10000UL

#endif /* AXK_CONFIG_H */
