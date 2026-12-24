<p align="left">
  <a href="README.md"><img src="https://img.shields.io/badge/lang-English-2f6f9f?style=flat-square" alt="English"></a>
</p>

<p align="center">
  <img src="https://github.com/Ai-Thinker-AiPi/.github/raw/main/profile/assets/logo-aipi-dark.png" alt="Ai-Thinker AiPi" width="420">
</p>

<h1 align="center">AiPi-OS-Lib</h1>

<p align="center"><em>AiPi-OS 公共制品分发仓</em></p>

---

**只交付制品，不放内核源码。** 本仓由内核私有仓 [`AiPi-OS`](https://github.com/Ai-Thinker-AiPi/AiPi-OS) 出包后同步而来，每个 tag 的制品内容与发布包逐字节一致；通过 git submodule 和 Releases，消费方与外部 CI 可以拿到交付的库、公共头、冻结配置和契约文档。

> **公开 ≠ 开源。** 制品是专有软件，许可见 [LICENSE](LICENSE)：可链接进产品固件并随产品制造销售（含量产与商业销售，免费）；不得反编译二进制、不得将制品作为独立 SDK 或组件包再分发、不得转发内核源码。

## 一、最新制品

| 字段 | 值 |
|---|---|
| 分发 tag | `aipi-os-beta-v0.0.42` |
| 内核 commit | `acf1279` |
| DDCP | `v1.0.0` |
| SDK | `v2.3.41` |
| ABI tag | `v1.9 = 0x7A43AB54` |
| 目标 | `bl618-freertos`（BL618DG / FreeRTOS / AP 核） |

一个 tag 就是一份完整制品。权威版本信息以 `VERSION` / `VERSION.json` 为准，全部历史 tag 见 Releases；**升级 = 换 tag**，不要在仓内改任何文件。

## 二、内容

```
lib/libaxk_core.a        内核静态库（装载器 / VM / 能力表 / ABI 标记 / 事件 / 邮箱 / 内存池）
include/axk/**           公共头文件（common / execution / comm / kernel / platform / service / packages）
config/axk_config.h      冻结的端口配置
port_sample/             平台适配层参考（g_axk_port 9 函数 + g_axk_osal 31 接口 + CMake 头文件查找）
bench/rt/                实时性台架源码
docs/                    公共契约（移植指南、host link、state/param、console/logdump 等）
LICENSES/                第三方许可与版本（AiPi-Magic-DDCP MIT + 版本戳）
VERSION · VERSION.json · MANIFEST.json · SYMBOLS.md · LICENSE
```

库内包含字节码装载/VM、能力注册表、调度器、事件/邮箱 IPC、内存池、诊断/持久化与 DDCP 传输层胶水。任务与平台适配由消费方提供的 `g_axk_osal` / `g_axk_port` 实现（本仓只有 `port_sample/` 参考）。DDCP 报文层头文件（MIT）位于 `include/axk/comm/`，其许可与版本戳见 `LICENSES/`。做新平台适配层时复制 `port_sample/` 并按其 README 填 TODO；头文件一律来自 `include/`，不要自己抄一份。`port_sample/CMakeLists.txt` 用 `find_path` 探测并查找不到就 `FATAL_ERROR` 报出所需目录；每个 `.c` 顶部再用 `__has_include` 兜底。

## 三、用法：作为 submodule

```bash
# 首次接入：钉 tag，不跟 main
git submodule add https://github.com/Ai-Thinker-AiPi/AiPi-OS-Lib.git libs/aipi-os
git -C libs/aipi-os checkout aipi-os-beta-v0.0.42
git add .gitmodules libs/aipi-os && git commit -m "chore(axk): 引入 AiPi-OS beta-v0.0.42"

# 升级
git -C libs/aipi-os fetch --tags
git -C libs/aipi-os checkout aipi-os-beta-vX.Y.Z
git add libs/aipi-os && git commit -m "chore(axk): bump AiPi-OS to <tag>"

# 新同事 / CI
git submodule update --init --recursive
```

产品仓里固定 tag 或 commit，生产环境不要跟浮动的 `master`。

## 四、校验

- **消费仓同步：** `MANIFEST.json` 为每个文件记录 SHA-256；消费仓的 preflight 与 `axk-sync.py --check` 会逐文件比对目标目录，不一致即报错。
- **发布 zip：** 解包前先按同名的 `.sha256` 文件校验。
- **版本四元组：** 核对 `VERSION` / `VERSION.json` 中的 lib tag、kernel commit、DDCP tag、SDK 与工具链。当前发布的关键值是 `sdk=v2.3.41`、`ddcp=v1.0.0`、`ABI tag v1.9 = 0x7A43AB54`、`gcc 14.3.0`、`RVC, double-float ABI`、`-fshort-enums`；任一不符就是拿错/编错了制品。

## 五、文档

| 语言 | 文档 |
|---|---|
| 中文 | [docs/porting.zh.md](docs/porting.zh.md) —— 适配说明：两张契约表、实现要点、头文件查找、验收清单 |
| English | [docs/porting.md](docs/porting.md) —— Porting guide |

`docs/` 里另有公共契约：`host-link.md`（上位机链路协议）、`state-param-contract.md`（运行状态与持久化参数）、`console-logdump-contract.md`、`exec-pluginless-test-plan.md`、`v1c-contract.md`、`board-test-m5-m6.md`。内核源码、issue 与开发约定在上游 [AiPi-OS 仓库](https://github.com/Ai-Thinker-AiPi/AiPi-OS)。

## 六、边界

1. 本仓**不接受**代码改动或 PR——制品只能由内核仓发布流程生成；
2. 不要手改本仓的 `.a`、头文件或 `config/axk_config.h`，`MANIFEST.json` 会当场抓出来；
3. 本仓只发核心二进制；平台适配实现（`g_axk_osal` / `g_axk_port`）归产品仓或平台源码包，本仓的 `port_sample/` 只是参考。
