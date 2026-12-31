# 论文数据复核与退化案例

本稿使用 [Step 8.7 首次独立留出](../step87_protocol.md)的封存观测。重建仅复算记录，不重跑调度计时，也不重新选择输入、校准表、对照或显著性门槛。重复运行核验程序不会增加独立样本量。

## 从仓库根目录复算

使用 Python 3.10 或更高版本。表格提取使用标准库，单元测试另需 pytest。

```sh
python -B -m pytest -p no:cacheprovider -q examples/test_paper88_data.py examples/test_holdout_opportunities.py
python -B examples/paper88_data.py --check
```

应看到 6 项测试通过。每个构建核对 184 个输入、3,312 项配置内配对、108 行分层比较，剔除数为 0。最后依次核对 8、7、216、7、24 行论文数据。去掉 `--check` 会在通过归档核验后重建下面五张 CSV，覆盖本目录下的同名派生表。命令不写入 [Step 8.7 归档](../../examples/step87/README.md)。

| 输出 | 每行表示什么 | 原始记录或复核入口 |
|---|---|---|
| [main.csv](data/main.csv) | 每构建四项预定主比较，包括调整区间、小图门槛及两种最差配置 | 各构建的 `timings1.csv.gz`、`timings2.csv.gz` → `cases.csv`、`groups.csv` |
| [contrasts.csv](data/contrasts.csv) | 两构建 × 六层 × 18 对，包含主比较、Full 与 capacity 以及分项消融 | [MSVC 分层表](../../examples/step87/msvc/groups.csv)、[GCC 分层表](../../examples/step87/gcc/groups.csv) |
| [workload.csv](data/workload.csv) | 六层与去重总计，列出完整试排次数、增加和失去的排除、试排跳数、扫描工作单元与日历查询 | `inputs.csv`、`audit.csv`、`gains.csv`、`opportunities.csv` |
| [gates.csv](data/gates.csv) | 一级机会、缺样、放宽门槛和二级条件分母 | `positions.csv.gz`、[校准表](../../examples/step85/model.csv)、`opportunities.csv`、`gates.csv` |
| [regressions.csv](data/regressions.csv) | 主比较在任一构建上相对或绝对最差的配置，另列同一配置在另一构建的结果 | [MSVC 逐例](../../examples/step87/msvc/cases.csv)、[GCC 逐例](../../examples/step87/gcc/cases.csv)及各自的 `audit.csv` |

### 完整性检查

1. [提取程序](../../examples/paper88_data.py)对每套归档调用 [冻结核验程序](../../examples/step87.py)，核对源码、输入清单与原始文件摘要。逐前缀核验候选可行性、当时上界、严格判败与并列保留，复核赢家、槽序、计算与通信预约和[独立重放](../step87_replay.md)。[独立统计程序](../../examples/independent87.py)再从两进程原始计时核算逐例端点、各组统计及主比较的两套区间。
2. 跨构建逐字节比较解压后的 DAG、三份位置记录与重放文件。逐行比较输入、审计、对照、工作量、增减、启用和修正后机会记录。宿主机诊断用时和 `peak_bytes` 只在各自构建内核验。后者按[容器容量](../../cpp/src/sp_tca_heft_scheduler.cpp)与[元素大小](../../cpp/src/window_scan.h)估算临时存储，两个构建中 473 行逐例审计的该值不同。两套逻辑计数一致，故只报告一份。
3. [勘误程序](../../examples/holdout_opportunities.py)按每一位置的判败标志重建一级漏检，再与逐例试排差、分层启用表和两套 `opportunities.csv` 对照。冻结版 `outcomes.csv` 的 `missed` 列误取未生成的键，恒为零。旧表仅供历史核验，论文漏检全部取自修正表。

## 分母、单位与判定

- `primary` 含 40 张基础图、120 个配置。`target` 是其高入度且路径共享的子集，20 张图、40 个配置。总计 `all` 按唯一配置汇总 primary、small、large、montage、seismology，共 65 张图、184 个配置。两个构建使用相同配置。公开来源仅有 4 张 Montage 和 3 张地震工作流基础图，变体随同一基础图重采样。
- 合计 28,264 个任务前缀、226,112 个可行位置。`ties` 是按下界和处理器编号访问时真实 EFT 恰等于当前上界的次数，共 13,335 次。工作量表中以方法名命名的列是完整试排数。`added` 比较同一位置上 fast 判败、tight 保留的次数，`lost` 反向计数，`added_cases` 统计至少一次新增的配置。全部配置中新增 688 个，失去 0 个。查询与试排跳的成本不同，不能直接折算成时间。`windows` 按共同截止的释放点、树根读取批次和回退时枚举的非空窗计数，不能当作互异子窗数。
- 一级到达 24,643 次，开启 21,698 次，直接紧窗可判败 7,798 次，实际命中 7,081 次。漏检 717 次均落在校准样本少于 32 的档，其中完全未见档有 27 次访问、2 次漏检，出现在 `s870200_middle` 和 `s870208_middle`。仅降样本门槛至 1 后多开 1,860 次，漏检剩 89 次。二级到达 14,617 次，开启 0 次。688 次新增机会中 72 次未到达二级，616 次到达后漏检。一级漏检和二级漏检的机会集合、条件分母各异。
- 耗时单位为宿主机 ns。每配置、每对照各取 20 轮中 A 和 B 的耗时中位数，再求比值 R = A/B 与节省量 D = A − B。R > 1 表示 B 更快。`better/equal/worse` 分别计 B 更快、持平、更慢的配置。`median_ratio`、`median_delta_ns`、`median_a_ns`、`median_b_ns` 各自取跨配置中位数，不能用最后两列互除或相减还原前两列。对 AB/BA 及两个进程分别按子样本重算。相对减速为 1/R − 1，绝对损失为 −D，两个最差配置可不同。
- [统计协议](../step87_statistics.md)按基础图簇重抽 20,000 次。所有比较给名义 95% 区间，预定八行另给 Bonferroni 调整的 99.375% 区间。只有在逐步等价且无缺失的前提下，调整下限严格超过 1，且同构建、同对照的小图 R 中位数至少为 1/1.05、最小值至少为 1/1.20，才记 `passes=1`。探索行的调整区间和通过标志留空。仅 MSVC 的 target 组 lower/multi 通过，GCC 对应调整下限约 0.983。

## 有新增排除时是否更快

将每个配置的新增排除与同配置的 tight/fast 配对耗时相连。下表为 fast 较慢数 / 对应配置数。分组依据已观察到的新增数，只用于解释，不参与启用或正式检验。

| 范围 | MSVC 有新增 | MSVC 无新增 | GCC 有新增 | GCC 无新增 |
|---|---:|---:|---:|---:|
| 主组 | 72/78 | 33/42 | 77/78 | 37/42 |
| 全部去重 | 98/108 | 60/76 | 107/108 | 66/76 |

以下 Python 片段可在仓库根目录复算。一次只连接一个构建，配置名为键。

```python
import csv
from pathlib import Path

for build in ("msvc", "gcc"):
    folder = Path("examples/step87") / build
    def load(name):
        with (folder / name).open(encoding="ascii", newline="") as f:
            return list(csv.DictReader(f))

    primary = {r["case"] for r in load("inputs.csv") if r["primary"] == "1"}
    added = {r["case"]: int(r["added"]) for r in load("opportunities.csv")}
    ratio = {r["case"]: float(r["ratio"]) for r in load("cases.csv")
             if r["a"] == "tight.light.cache" and r["b"] == "fast.light.cache"}
    assert added.keys() == ratio.keys()
    for scope, ids in (("primary", primary), ("all", added)):
        for positive in (True, False):
            values = [ratio[i] for i in ids if (added[i] > 0) == positive]
            print(build, scope, positive, sum(v < 1 for v in values), len(values))
```

## 三个退化案例

下例均来自[最差配置记录](data/regressions.csv)。字段 `a_trials` 和 `b_trials` 指本行比较的算法。附带的 tight、fast、windows 和查询数仅用于解释固定多窗的潜在工作量，不能算入未执行多窗扫描的 multi。

| 配置和比较 | 试排次数 A → B | MSVC 的 R | GCC 的 R | 可复核的现象 |
|---|---:|---:|---:|---|
| s870131_middle，tight/fast | 211 → 209 | 0.809 | 0.813 | fast 记录 2,208 个扫描工作单元，查询 776 → 4,915。MSVC 多耗 1,034.05 μs，为主组该对照最大绝对损失。 |
| s870118_middle，lower/fast | 314 → 270 | 0.697 | 0.831 | tight 已降至 279 次。新增 9 次判败伴随 1,123 个扫描工作单元，查询 703 → 2,624。MSVC 两端中位数 1,617.4 和 2,321.1 μs。 |
| s870126_middle，lower/multi | 351 → 310 | 0.829 | 0.937 | 两构建均为目标组该对照的最小 R。MSVC 分进程 R 为 0.992、1.009，GCC 为 0.934、0.942。 |

第三例说明合并轮次后分别取端点中位数再相除，结果可能落在两个进程比值之外。该例仍计入全部统计，现有记录不足以把 MSVC 的全部耗时差归因于算法。所有时间均指这台主机的规划过程，模拟工期未改变。
