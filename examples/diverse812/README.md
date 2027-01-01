# Step 8.12　七候选对照与安全早停

[实验解读](../../docs/step812_results.md) · [附表](../../docs/step812_tables.md) · [算法与等价性](../../docs/step812_algorithm.md) · [预注册协议](../../docs/step812_protocol.md) · [冻结提交](https://github.com/ajsjsjjbshshsj/HCDS/commit/0d26981d6c2904bdac6fd4ba8ccbe90d691ad4da)

## 从归档独立核对

在仓库根目录执行，Python 3.10 以上。前四项仅用标准库。去掉 --check 会重建对应派生表。重绘另运行 `python -B examples/diverse812/figure812.py`，需要 Matplotlib。

```sh
python -B examples/diverse812/development.py
python -B examples/diverse812/report812.py --check
python -B examples/diverse812/chains812.py --check
python -B examples/diverse812/summary812.py --check
python -B -m pytest -p no:cacheprovider -q examples/diverse812
```

预期先复核开发扫描 404 例、48 条汇总。正式批次 384 个配置、11,136 项调度结果、18,816 条分轮记录、27,648 项纳秒计时。复算读取完整库的任务和跳，重建预计申请顺序、错序负担、各任务截止时间及首次可停止位置，核对传输、计算和独立重放。压力组不参加校正。事后最短计划只作诊断。

## C++17 构建和最小案例

独立 CMake 工程在同一翻译单元复用原试排、提交和前瞻，不改旧代码。MSVC 使用 x64 开发者终端，Windows 可补 .exe。

```sh
cmake -S examples/diverse812 -B build-diverse -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_TRY_COMPILE_CONFIGURATION=Release
cmake --build build-diverse --parallel 6
ctest --test-dir build-diverse -C Release --output-on-failure
./build-diverse/test812 regression
```

三张旧图应重新选纯 wave。输出为 1224 → 798.573、1731.16 → 918.967、741.521 → 676.018 模拟秒。另用 test812 deadline 核验手算图，最佳比较值 10，后继最短时长 3 和 4。当前任务完成于 4 时，前缀检查仍允许，后继检查已经可以停止。恰好为 3 时保留。

## 新目录复测

先在另一构建核对六份确定性文件。开发量可用 `./build-diverse/develop812 examples/adaptive811/public build-diverse/dev.csv` 重算，按行对照 [development.csv](development.csv)。第二段含完整计时，单独执行。计时无需与归档相同。

```sh
./build-diverse/study812 catalog build-diverse/check
./build-diverse/study812 audit build-diverse/check
python -B examples/diverse812/compare812.py build-diverse/check

python -B examples/diverse812/study812.py run build-diverse/study812 build-diverse/new-run
python -B examples/diverse812/compare812.py build-diverse/new-run
```

run 要求 Release 和单配置构建，自动锁定执行文件，记录运行时 HEAD。原报告的 --check 只接受冻结批次。不能把复测时钟写回原目录。

## 数据字典

| 记录 | 定义 |
|---|---|
| [清单](manifest.csv)、[源码锁](lock.json)、[输入](archive/dag.txt.gz)、[运行记录](archive/run.json) | 继承 [8.11 输入与时间线口径](../adaptive811/README.md#数据字典)。case 是唯一配置，group 是基础图，family 取 general、sync、skew。network 表示拓扑，tail 固定 na，seed 为种子，target 和 ccr 分别记录目标与实测 CCR，shape 与 input 分别锁定编号边集与实例。design.csv 未附摘要 |
| [开发扫描](sweep.csv) | protect 表示 Full 是否免罚，scale 为系数，参照列为工期改善，worst 和 tail 为最大相对损失与超 10% 数。public 只含旧开发数据 |
| [完整轮库](archive/plans.txt.gz) | 每块 case 后缀是单轮名。task 行依次为任务 ID、处理器 ID、规划完成秒数，按提交顺序。hop 行为源、目标、出边下标、跳序、链路 ID、规划开始与结束秒数。单机不需跳。独立风险计算用前一跳结束或生产者完成时刻作为申请时间 |
| [诊断](archive/rounds.csv.gz) | 每个 case、engine、round 一行。certified 表示可使用安全检查。tasks、trials、probes、excluded 为已排任务、完整位置、接收位置探测及槽排除数。stop 为 0 完成、1 前缀、2 逆向截止。planned 为当时最大完成值。完成轮的 risk 和 score 为 D 与比较值，零门槛不提取 D，截断轮两列均填 0。incumbent 是本轮之前的最佳比较值。last、finish、limit 为最后已访任务 ID、完成时刻、该任务截止或原上界。单机后三列填 0 |
| [运行](archive/runs.csv.gz)、[重放](archive/trace.txt.gz) | trace 对相同映射及槽序去重。模拟秒记录 makespan、compute、service 和 wait，utilization = service/(链路数 × makespan)。predicted 是获选轮的 P，pick 是轮名。计数在 8.9 both、六单轮和组合按采集口径求和，未采集填 0、空或 na |
| [计时](archive/time1.csv.gz)、[第二进程](archive/time2.csv.gz)、[汇总](tables/cost.csv)、[逐进程诊断](tables/phases.csv) | phase 是进程，pair 是正逆序对，reverse 为方向，position 是零基位置，ns 为宿主机纳秒。中位值单位 μs。ratio 为配对 T(A)/T(B)，slower 为 B 更慢例数。phases 为补充诊断，使用单个进程内的四次中位数 |
| [效应](tables/effects.csv)、[覆盖](tables/coverage.csv) | ratio 为组等权 M(A)/M(B)，reduction 为 1−1/ratio。名义和校正比值区间分别为 lo/hi、adjlo/adjhi，support 只对正式项填值。胜平负从 B 看。p95 与 max_loss 为 B/A−1 的分位和最大值，max_seconds 为 B−A 最大值。prefix 与 tail 分别为两种停止轮数，tail_cases 和 any_stop 按配置计。omitted 为因截断未访的位置，不含 excluded |
| [截止贡献](tables/deadlines.csv) | 仅列后继截止触发记录，new_stop=1 表示原 both7 要跑完，0 表示截断发生得更早。saved_tasks、saved_trials、saved_probes 为相同位置和前缀规则下省去的任务数、试排和探测 |
| [选择](tables/decisions.csv)、[换轮](tables/margin.csv)、[关键链](tables/critical.csv) | distinct 按映射和槽序去重，vs 列是 suffix7 相对损失，hindsight 和 gap 是事后实际最短轮和错失秒数。switched 按轮名计，可包含相同映射。关键链 event 为任务或传输跳，resource 为处理器或链路，cause 标明紧约束来源。每例每法只取一条链，并列时采用原 8.9 的固定回溯规则 |
