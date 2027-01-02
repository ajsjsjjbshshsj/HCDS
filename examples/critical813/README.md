# Step 8.13　关键链风险与单机保护

[实验解读](../../docs/step813_results.md) · [附表](../../docs/step813_tables.md) · [算法与等价性](../../docs/step813_algorithm.md) · [预注册协议](../../docs/step813_protocol.md) · [冻结提交](https://github.com/ajsjsjjbshshsj/HCDS/commit/6214e5488584f09869dc938b297d0ce2803594e7)

## 从归档独立核对

在仓库根目录执行，Python 3.10 以上。前四项仅用标准库。去掉 --check 会重建对应派生表。重绘另运行 `python -B examples/critical813/figure813.py`，需要 Matplotlib。

```sh
python -B examples/critical813/calibrate813.py
python -B examples/critical813/report813.py --check
python -B examples/critical813/chains813.py --check
python -B examples/critical813/summary813.py --check
python -B -m pytest -p no:cacheprovider -q examples/critical813
```

预期开发扫描 384 例、90 行。另有正式 384 个配置、15,360 项结果、24,192 条轮记录、9,216 条传播特征和 24,576 项纳秒计时。复算从任务、链路、逐跳计划重建四种资源图，逆向恢复全部紧前驱，检查同分、保护、首次停止和独立重放。预测一致的检查仅针对完整视图。事后最短轮只用于估计错失。

## C++17 构建和最小案例

独立 CMake 工程在同一翻译单元复用原试排、提交和前瞻，不改旧代码。MSVC 使用 x64 开发者终端，Windows 可补 .exe。

```sh
cmake -S examples/critical813 -B build-critical -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_TRY_COMPILE_CONFIGURATION=Release
cmake --build build-critical --parallel 6
ctest --test-dir build-critical -C Release --output-on-failure
./build-critical/test813 regression
```

用 test813 projection 核对手算图，原规划 9 秒，按申请更新后 11 秒，移除槽边 10 秒，移除链路串行边 9 秒。regression 复核两张旧退化图，预期分别选择 wave 和 serial。成功退出码均为 0。

## 新目录复测

先在另一构建核对七份确定性文件。开发量可用 `./build-critical/develop813 build-critical/dev.csv` 重算，按行对照 [development.csv](development.csv)。第二段含完整计时，单独执行。计时无需与归档相同。

```sh
./build-critical/study813 catalog build-critical/check
./build-critical/study813 audit build-critical/check
python -B examples/critical813/compare813.py build-critical/check

python -B examples/critical813/study813.py run build-critical/study813 build-critical/new-run
python -B examples/critical813/compare813.py build-critical/new-run
```

run 要求 Release 和单配置构建，自动锁定执行文件，记录运行时 HEAD。原报告的 --check 只接受冻结批次。不能把复测时钟写回原目录。

## 数据字典

| 记录 | 定义 |
|---|---|
| [输入清单](manifest.csv)、[锁](lock.json)、[环境](archive/run.json) | case 配置名，group 为基础图，family 分层。输入、计划及事件行格式沿用 [8.12](../diverse812/README.md)。时间以秒计 |
| [开发](development.csv)、[扫描](sweep.csv) | 旧输入的 round 是 0～6 轮标签，planned、projected 分别为 P、C。scale 与 margin 为开发系数与保护宽度。按层报告 guarded 改选数、各基线改善率、最大损失和超 10% 数 |
| [预测](archive/features.csv.gz)、[误差](tables/projection.csv) | round 轮名，view 评分视图，projected 为 C，inversions、critical 是 I、K，slot_edges 是关键链上紧槽边数。stable 和 quiet 分别为 I、K 为零，wrong 为对应误差非零数。mae 为各多机轮的平均绝对秒数误差 |
| [诊断](archive/rounds.csv.gz) | 每个 case、engine、round 一行。certified 表示可使用安全检查。tasks、trials、probes、excluded 为已排任务、完整位置、接收位置探测及槽排除数。stop 为 0 完成、1 前缀、2 逆向截止。planned 为当时最大完成值。完成轮的 risk 和 score 在旧评分为 D 与比较值，在 chain 系列为 max(0,C−P) 与 max(P,C)，零门槛不提取 D，截断轮两列均填 0。incumbent 是本轮之前的最佳比较值。last、finish、limit 为最后已访任务 ID、完成时刻、该任务截止或原上界。单机后三列填 0 |
| [运行](archive/runs.csv.gz)、[重放](archive/trace.txt.gz) | trace 对相同映射及槽序去重。模拟秒记录 makespan、compute、service 和 wait，utilization = service/(链路数 × makespan)。predicted 是获选轮的 P，pick 是轮名。计数在 8.9 both、六单轮和组合按采集口径求和，未采集填 0、空或 na |
| [计时](archive/time1.csv.gz)、[第二进程](archive/time2.csv.gz)、[汇总](tables/cost.csv)、[逐进程诊断](tables/phases.csv) | phase 是进程，pair 是正逆序对，reverse 为方向，position 是零基位置，ns 为宿主机纳秒。中位值单位 μs。ratio 为配对 T(A)/T(B)，slower 为 B 更慢例数。phases 为补充诊断，使用单个进程内的四次中位数 |
| [效应](tables/effects.csv)、[覆盖](tables/coverage.csv) | ratio 为组等权 M(A)/M(B)，reduction 为 1−1/ratio。名义和校正比值区间分别为 lo/hi、adjlo/adjhi，support 只对正式项填值。胜平负从 B 看。p95 与 max_loss 为 B/A−1 的分位和最大值，max_seconds 为 B−A 最大值。prefix 与 tail 分别为两种停止轮数，tail_cases 和 any_stop 按配置计。omitted 为因截断未访的位置，不含 excluded |
| [截止贡献](tables/deadlines.csv) | 仅列旧 suffix7 的后继截止触发记录，new_stop=1 表示原 both7 要跑完，0 表示截断发生得更早。saved_tasks、saved_trials、saved_probes 为相同位置和前缀规则下省去的任务数、试排和探测 |
| [选择](tables/decisions.csv)、[换轮](tables/margin.csv)、[关键链](tables/critical.csv) | distinct 按映射和槽序去重，vs 列是 chain_stop 相对损失，hindsight 和 gap 是事后实际最短轮和错失秒数。switched 按轮名计，可包含相同映射。关键链 event 为任务或传输跳，resource 为处理器或链路，cause 标明紧约束来源。每例每法只取一条链，并列时采用原 8.9 的固定回溯规则 |
| [拓扑分层](tables/topology.csv) | 按 direct、rack 分开比较 chain_stop 和各参照。每层每图同为两个规模，几何平均与按图等权一致。仅为探索，不追加显著性检验 |
