# Step 8.11　单机候选、动态回退和规划早停

[实验结果](../../docs/step811_results.md) · [算法及边界](../../docs/step811_algorithm.md) · [预注册协议](../../docs/step811_protocol.md) · [冻结提交](https://github.com/ajsjsjjbshshsj/HCDS/commit/c3c7b8c88cce2a27cd12ed60a7b7e19104994355) · [图表](../../docs/step811_effects.pdf)

## 只读核查

在仓库根目录用 Python 3.10+ 执行。前五项只用标准库。report 会查锁、重建公开输入、按配置复核事件、预算、选择、截止条件、计时平衡和 18 个正式区间。chains 从同一归档反向追踪紧约束，每个案例和方法只取一条并列关键链。每次省略 --check 会重写相应派生表。重绘命令为 `python -B examples/adaptive811/figure811.py`，需要 Matplotlib。

```sh
python -B examples/adaptive811/inputs811.py
python -B examples/adaptive811/development.py
python -B examples/adaptive811/report811.py --check
python -B examples/adaptive811/chains811.py --check
python -B examples/adaptive811/summary811.py --check
python -B -m pytest -p no:cacheprovider -q examples/adaptive811
```

预期 15 份来源生成 29 份输入，开发集 400 例及 24 条汇总。留出集 404 例、10,908 次调度结果、12,524 条分轮诊断、19,392 项调度时间。完整性复算不会再次启动调度器。原始重放审计沿用 [8.9](../placement89/verify89.py)，对在线严格 FCFS 独立处理就绪与传输。

## 从 C++17 构建

使用独立 CMake 项目，防止修改历史实验的构建和源码。沿用 order810 的私有试排、提交与前瞻实现，包含一次对应翻译单元。MSVC 使用 x64 开发者终端。Windows 运行 study811 时可补 .exe。

```sh
cmake -S examples/adaptive811 -B build-adaptive -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_TRY_COMPILE_CONFIGURATION=Release
cmake --build build-adaptive --parallel 6
ctest --test-dir build-adaptive -C Release --output-on-failure
./build-adaptive/study811 demo build-adaptive/example examples/order810/public
```

最小回归用的是两个旧例。example/runs.csv 的 fast 行应为通用 810129 direct p8 选 rank_q、1,040.77001953125 s，同步 810239 direct p8 选 serial、866 s。两例仅说明选择变化。

## 重跑

以下命令的输出目录须为新路径。第一段只生成输入并做完整差分审计，可在另一个编译器上复核。第二段额外包含两个计时进程，单独运行，勿与其他批量作业并行。复测无需与历史计时相同。复测版 run.json 记录实际 HEAD，归档 --check 只核对原冻结批次。

```sh
./build-adaptive/study811 catalog build-adaptive/recheck examples/adaptive811/public
./build-adaptive/study811 audit build-adaptive/recheck examples/adaptive811/public
python -B examples/adaptive811/compare811.py build-adaptive/recheck

python -B examples/adaptive811/study811.py run build-adaptive/study811 build-adaptive/new-run
python -B examples/adaptive811/compare811.py build-adaptive/new-run
```

## 数据字典

| 记录 | 定义 |
|---|---|
| [来源](public/manifest.csv)、[索引](public/sources.json) | upstream 无损保存上游原字节。URL 和 SHA-256 锁定版本，strict_status 为原始转换状态，zero_runtime 和 zero_memory 为零值数。ms1 和 ms10 共用图结构。保留[上游许可](../placement89/public/upstream/LICENSE)和 [GPL 文本](../placement89/public/upstream/COPYING)。任务和传输换算沿用 [8.9 数据字典](../placement89/README.md#数据字典) |
| [清单](manifest.csv)、[输入](archive/dag.txt.gz)、[锁](lock.json)、[运行元数据](archive/run.json) | case 唯一配置、group 基础图、family 工作负载、network 拓扑、tail 公开转换版本或 na、seed 公开用 0、target=0 指建模原带宽、ccr 实际比值。shape 和 input 摘要分别锁编号边集和完整实例。design.csv 为追加摘要前的清单 |
| [开发](development.csv.gz)、[扫描](sweep.csv) | 旧图每轮的规划标量。扫描只读 planned、exposure、service 和 8.10 已存单轮模拟工期。vs_full、vs_guard 为相对改善 |
| [运行](archive/runs.csv.gz)、[时间线](archive/trace.txt.gz) | trace 按相同映射及槽序去重。事件字段沿用 8.9。makespan、compute、service、wait 为模拟秒，utilization = service / (有向链路数 × makespan)。predicted 为所选轮规划最大值，pick 为轮名。trials 记录 both、原六单轮及组合试排，probes 为后继位置探测数，excluded 只计被槽下界排除的位置，整轮提前停止后的未访位置另算。未采集时填 0、空或 na |
| [分轮](archive/rounds.csv.gz) | bank 是七个独立完整方案的统计，certified 和 incumbent 置 0。另四引擎各有六条，按固定编号落盘。certified 表示可启用优化，tasks 为已排任务数，stopped 表示截断。planned、exposure、service、margin、score 对应 P、W、H、μ 和比较值，Full 与单机不提取 W/H，截断只保留前缀 P。incumbent 为进入本轮前最佳比较值，首轮单机用 0 |
| [计时一](archive/time1.csv.gz)、[计时二](archive/time2.csv.gz)、[成本](tables/cost.csv) | phase 进程，pair 正逆序对，reverse 方向，position 区组中的零基位置，ns 单次纳秒。汇总先按配置取八次中位数，median_a_us 和 median_b_us 是跨配置中位微秒，ratio 为按基础图等权的 A/B 几何均值，slower 是 B 较慢例数 |
| [效应](tables/effects.csv)、[覆盖](tables/coverage.csv) | ratio 为 A/B，reduction 为 1−1/ratio。lo/hi、adjlo/adjhi 为比值名义及校正区间。support 仅用于正式检验。wins、ties、losses 从 B 看。over10 严格超过 10%。p95、max_loss 为 B/A−1 的分位与最大值，max_seconds 为 B−A 最大值。stopped 为截断轮数，any_stop 为至少一次截断的配置数，certified 仅对四引擎采集 |
| [门槛](tables/margin.csv)、[逐例选择](tables/decisions.csv)、[关键链](tables/critical.csv) | switched 为 fast 与指定对照不同轮的例数，helped、unchanged、hurt 为其中胜、平、负。vs 列为相对损失。hindsight 和 gap 仅作事后诊断，给出同六轮实际最短者和错失秒数。关键链 event 为任务或传输跳，resource 为处理器或链路，cause 为原点、依赖、计算槽或链路，start/end 为模拟秒 |
