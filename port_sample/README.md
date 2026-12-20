# port_sample —— 平台适配层示例（两张表，共 40 个接口）

外部仓库**只需要写这一个目录的源码**：把下面的 `.c` 拷进自己仓（例如 `port/`），
填掉 `TODO`，再提供 `g_axk_port` / `g_axk_osal` 两个全局表，内核就能跑起来。
头文件**不要自己抄一份**——从制品里取（`libs/axk/include`）。

## 一、两张表

| 表 | 头文件 | 个数 | 本目录文件 |
|---|---|---|---|
| 平台契约 `g_axk_port` | `axk/platform/axk_port.h` | 9 | `aipi_os_port_sample.c` |
| OS 适配 `g_axk_osal` | `axk/kernel/axk_osal.h` | 31（任务 5 / 时间 3 / 互斥 4 / 信号量 5 / 队列 5 / 定时器 5 / 临界诊断 4） | `aipi_os_osal_sample.c` |

## 二、三步接入

```bash
# 1) 制品（含头文件）作为 submodule 挂进来
git submodule add https://github.com/Ai-Thinker-AiPi/AiPi-OS-Lib.git libs/axk
git -C libs/axk checkout aipi-os-beta-v0.0.3

# 2) 把示例拷成自己的适配层
cp -r libs/axk/port_sample port

# 3) 编译时把制品 include 加进搜索路径（CMake 见本目录 CMakeLists.txt）
#    -I libs/axk/include
```

## 三、头文件怎么找（关键）

适配层源码**不能假设头文件就在旁边**，要按两级规则查找：

1. **构建期**：`CMakeLists.txt` 用 `find_path(AXK_INCLUDE_DIR NAMES axk/kernel/axk_osal.h ...)`
   依次探测 `../include`、`../libs/axk/include`，找不到就 `FATAL_ERROR` 并给出放置提示；
2. **编译期兜底**：每个 `.c` 顶部用 `__has_include` 检查，
   缺头文件时用 `#error` 直接说清"把制品 include 加进 -I"，而不是抛一堆未定义类型。

这样外部仓**自带的同名头文件不会悄悄顶替制品头文件**——`find_path` 按 `HINTS` 顺序优先取制品目录；
若外部仓把旧版头文件放进了自己的 include 路径，版本一致性由产品仓的 `tools/preflight.py`（MANIFEST 逐文件 SHA256）兜住。

## 四、红线

1. 只在本目录/`port/` 写实现，**不要改制品里的头文件与 `config/axk_config.h`**；
2. 中断上下文只调 `*_isr` 后缀的接口，单次 ≤ 50 µs；
3. 所有对象静态存储（`axk_*_t` 里的 `opq` 槽就是放原生对象的地方，尺寸由 `axk_config.h` 定死）；
4. 示例里的 `return AXK_ERROR` 是"未实现"语义，不是可用实现——复制后必须逐个填掉。
