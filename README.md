# AiPi-OS Lib —— 制品仓（公开）

本仓**只放制品，不放源码**。内容由内核私有仓 [`AiPi-OS`](https://github.com/Ai-Thinker-AiPi/AiPi-OS) 出包后同步而来，逐字节一致；作用是让**公开仓与外部 CI 也能通过 git submodule 同步**（私有仓的 Release 外部读不到）。

> **公开 ≠ 开源。** 制品是专有软件，许可见 [LICENSE](LICENSE)：可随产品固件编译、可只读引用，**不得反编译、不得单独再分发**。

## 版本

| 版本 tag | 目标 | 库 |
|---|---|---|
| `aipi-os-beta-v0.0.1` | `bl618-freertos`（BL618DG / FreeRTOS / AP 核） | `lib/libaxk_core.a` |

一个 tag 就是一份完整制品；**升级 = 换 tag**，不要在仓内改任何文件。

## 内容

```
lib/libaxk_core.a          内核静态库（装载器 / VM / 能力表 / ABI 标记 / 事件 / 邮箱 / 内存池）
include/axk/**             公共头文件（common / execution / kernel / platform）
config/axk_config.h        冻结的端口配置（OPQ 88/88/96/96、任务 6、队列 8、定时器 8）
port_sample/               平台适配层示例（g_axk_port 9 函数 + g_axk_osal 31 接口 + CMake 头文件查找）
VERSION · MANIFEST.json · SYMBOLS.md · LICENSE
```

**`port_sample/` 怎么用**

```bash
cp -r libs/axk/port_sample port          # 拷成自己的适配层
# 逐个填 TODO；头文件从 libs/axk/include 取，不要自己抄一份
```

头文件查找是两级的：`port_sample/CMakeLists.txt` 用 `find_path` 依次探测
`../include`、`../libs/axk/include`，找不到直接 `FATAL_ERROR` 报"该放哪"；
每个 `.c` 顶部再用 `__has_include` 兜底，缺头文件时 `#error` 指出该加哪个 `-I`。

## 用法：作为 submodule

```bash
# 首次接入（钉 tag，不跟 main）
git submodule add https://github.com/Ai-Thinker-AiPi/AiPi-OS-Lib.git libs/axk
git -C libs/axk checkout aipi-os-beta-v0.0.1
git add .gitmodules libs/axk && git commit -m "chore(axk): 引入 AiPi-OS beta-v0.0.1"
```

升级：

```bash
git -C libs/axk fetch --tags && git -C libs/axk checkout aipi-os-v0.1.0
git add libs/axk && git commit -m "chore(axk): bump to v0.1.0"
```

新同事 / CI：

```bash
git submodule update --init --recursive
```

## 文档

| 语言 | 文档 |
|---|---|
| 中文 | [docs/porting.zh.md](docs/porting.zh.md) —— 适配说明：两张契约表、实现要点、头文件查找、验收清单 |
| English | [docs/porting.md](docs/porting.md) —— Porting guide |

## 校验

- `MANIFEST.json` 里每个文件都有 SHA256，产品仓 `tools/preflight.py` 会自动逐文件比对；
- 关键判据：`sdk=v2.3.40`、`abi=RVC, double-float ABI`、`GCC 14.3.0`、`-fshort-enums`——任一不符就是编错了。

## 边界

1. 本仓**不接受**代码改动或 PR（制品只能由内核仓出包生成）；
2. 不在本仓手改 `.a`、头文件或 `config/axk_config.h`——`MANIFEST.json` 会当场抓出来；
3. 平台层（`g_axk_osal` / `g_axk_port`）不在本仓，由产品仓实现（或将来由平台源码包提供）。
