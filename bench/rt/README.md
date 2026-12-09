# 实时性台架（rt_bench）

给"硬实时"提供可复现的数字：延迟、抖动、时间源一致性、Soak 观测。
同一份 `rt_bench.c` 在主机 pthread 端口和目标板 bl618 上都能跑，只换端口实现。

## 量什么

| 指标 | 含义 | 默认阈值（max / p99，µs） |
|---|---|---|
| `switch_latency` | 唤醒对方任务并等它响应的半往返 | 50 / 30 |
| `mutex_cycle` | 无竞争加解锁开销 | 20 / 10 |
| `periodic_jitter` | 周期任务相邻两次唤醒的实际间隔与期望之差 | 2000 / 1000 |
| `clock_drift` | `osal.now_us` 与 `port.now_us` 的累计偏差（S8 要求同源） | 50 / 20 |
| `SOAK` | 按时打印栈余量，观察长时间运行是否发散 | 人工判读 |

阈值在 `tools/rtbench/thresholds.json`，可按实测收紧；超标即报告判 ❌。

## 主机侧（验证链路，不代表实时性）

```bash
cmake -S . -B build-bench -DAXK_ARCH=host -DAXK_OS=linux -DAXK_BUILD_RTBENCH=ON
cmake --build build-bench --target rtbench
./build-bench/bench/rt/rtbench | tee run.log

python3 tools/rtbench/collect.py --file run.log --out rt-report.md
python3 tools/rtbench/collect.py --selftest     # 不接设备，自检报表链路
```

主机数字只用于流程验证与趋势对比，**不能**当成硬实时指标。

## 目标板（真机数据）

`rt_bench.c` 只依赖 `g_axk_osal` / `g_axk_port`，接入产品工程只需两步：

1. 把 `bench/rt/rt_bench.c`、`rt_bench.h` 加入编译；
2. 在 `main()` 完成板级初始化、`g_axk_osal` / `g_axk_port` 就绪之后调用：

```c
#include "rt_bench.h"

static void rtbench_task(void *arg)
{
    rt_bench_cfg_t cfg = { .iterations = 200000U, .soak_sec = 60U, .period_ms = 10U };
    (void)rt_bench_run_all(&cfg);
    for (;;) { g_axk_osal->task_delay(1000U); }
}
```

> 目标板接入需要在产品仓加这一个文件与一行调用。按当前约定（MagicV1 仓不动），
> 这一步留给产品仓的负责人执行；台架代码与采集链路已就绪。

串口采集（921600）：

```bash
python3 tools/rtbench/collect.py --port COM7 --baud 921600 --seconds 300 --out rt-report.md
```

## 读结果

- **max 优先于 mean**：硬实时看最坏情况，均值没有意义；
- 单次跑够 **≥10 万样本**再谈百分位，否则 p99 是噪声；
- `clock_drift` 若持续线性增长，说明两个时间源不同源（S8），必须先修时基再看别的指标；
- 每次改端口实现、改 `axk_config.h`、换 SDK 版本后都要重跑，结果一并归档。

## 已知限制

1. 台架自计时用的是端口时基，测不出"中断延迟"的绝对真值——那需要 GPIO 翻转 + 逻辑分析仪对拍；本台架给的是同源相对值，趋势与回归足够，绝对上限仍需硬件测量确认。
2. 主机端口上 `clock_drift` 会稳定超标，因为它与 OSAL 用了不同时钟；这是**主机端口的真实缺陷**，也是台架的第一项产出。
