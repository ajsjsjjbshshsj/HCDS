# HCDS · 异构集群 DAG 调度

**[研究问题](docs/research_problem.md)**　当两份输入竞争同一条链路时，把其中一个任务放到较慢的处理器上，能否让汇合任务更早拿齐输入，缩短整个工作流的模拟工期？

**当前进度**　Step 1–3 已实现任务 DAG 与环检测、异构处理器与内存检查、有向网络静态路由，以及计算和逐跳传输的离散事件模拟。Step 4.1 支持静态 FCFS 和严格运行时 FCFS。Step 4.2 已实现经典 HEFT 的[平均计算成本与静态通信成本](cpp/src/scheduling_cost.cpp)、[向上秩与按秩排序](cpp/src/task_rank.cpp)、[插空放置](cpp/src/heft_scheduler.cpp)和固定槽序重放。Step 4.3 已复现[经典 CPOP](docs/algorithm_plan.md#step-43-经典-cpop)，按双向秩选出一条关键路径并固定其处理器。

Step 4.4 已实现[拓扑无排队对照与 Full TCA-HEFT](docs/algorithm_plan.md#step-44-的两组通信对照)。两组按同一规则选路，Full 额外为每个候选处理器试排共享链路。

Step 4.5 已完成[通信顺序与汇合等待诊断](docs/step45_results.md)。三处理器的六组模拟中，改放 X 都让 J 提前 2 s 启动，整图却有两次退化、一次持平、三次改善。[原始记录](examples/step45/)同时保留 Full 和手工配对方案。

Step 5.1 已实现[竞争任务 X 改放与评分消融](docs/step51_results.md)。六组三处理器例中，联合评分只改放后三组，分别缩短 1、2、2 s。129 组开发输入中也保留了退化 2 s 的例子。原 Full 仍可独立运行。

Step 5.2 已实现 [SP-TCA-HEFT 多级安全剪枝](docs/step52_results.md)。229 个开发输入上，全部提交、预约与独立重放和原 Full 一致。试排减少 67.23%，96 个分层 DAG 的调度耗时中位数下降，旧小图多数更慢。

Step 6 已完成[正式配对与独立留出验证](docs/step6_results.md)。800 个通用与同步图中，联合评分未触发，未观察到工期改善。等价剪枝减少 78.84% 的完整试排，宿主机配对加速比中位数为 MSVC 1.327 倍、GCC 1.213 倍。另列 80 个压力案例，保留 4 次改放退化。

**[Step 7 · 论文与复试答辩](docs/step7/README.md)**　[论文初稿](docs/step7/thesis.docx) · [论文 PDF](docs/step7/thesis.pdf) · [答辩 PPTX](docs/step7/defense/HCDS-defense.pptx) · [讲稿与追问](docs/step7/defense/README.md) · [重建命令](examples/README.md#step-7-复核与排版)

多级安全剪枝的主要收益来自第一级。第三级在 43 个输入中多排除 123 个位置，单独的耗时收益很小。联合评分在压力组 61 个可比前缀中准确估计了两个出口的完成时刻，仍有 4 次改放因未排任务争用计算槽而延长整图工期。适用条件见[相关工作与创新边界](docs/step7/related_work.md)和[规划书](docs/project_plan.md#开发顺序与验收)。

**[Step 8.1 · 28 篇文献对照与投稿定位](docs/step81/README.md)**　经典过载检验已能识别原来的晚到输入反例。[跨两跳手算与小规模枚举](docs/step81/checks.md)进一步区分了上游等待、窗口判败和启用成本。

**[Step 8.2 · 强对照与开发集计时](docs/step82_results.md)**　两套构建分别复核 176 例，原 Full 和四级 SP 的提交、预约与独立重放一致。160 例主组均选 capacity 作后续强固定对照，16 个小图探针全部减速。见[顺序与输出影响](docs/step82_effects.png)、[原始计时](examples/step82/)及[重建命令](docs/step82_results.md#如何复现)。

**[Step 8.3 · 寻路前下界、缓存与试排早停](docs/step83_results.md)**　两套构建逐步等价。160 例轻量无缓存主组上，T(capacity)/T(both) 中位比为 MSVC 1.151、GCC 1.131。双方均缓存时为 0.965、1.033。寻路前界节省了部分查询，早停没有稳定净加速。见[消融图](docs/step83_ablation.png)、[安全证明](docs/step83_safety.md)和[重建命令](examples/README.md#step-83-寻路缓存与试排早停)。

**[Step 8.4 · 多时间窗容量剪枝](docs/step84_results.md)**　176 例开发输入在两套构建上与 Full 逐步等价。160 例主组中，完整多窗比 capacity 多排除 45 个候选，其中 20 个可由直接收紧计算槽截止解释。其余 25 个仅占直接紧窗放行位置的 0.233%。轻量无缓存的 T(tight)/T(fast) 中位数为 MSVC 0.992、GCC 0.991，未观察到净加速。见[消融图](docs/step84_effects.png)、[快速检验](docs/step84_scan.md)和[复现实验协议](docs/step84_protocol.md)。

**[Step 8.5 · 自适应安全剪枝](docs/step85_results.md)**　原 Full 逐步等价，176 例开发输入两套构建通过。固定单窗与多窗各有自适应对照。160 例主组轻量无缓存下，T(fast)/T(multi) 为 MSVC 1.002、GCC 1.004，T(capacity)/T(multi) 为 0.993、0.995。一级漏检来自缺样，子窗未开启。未达到取代 capacity 的条件。见[启用与计时图](docs/step85_effects.png)、[实验协议](docs/step85_protocol.md)和[复核命令](examples/README.md#step-85-自适应安全剪枝)。

**[Step 8.6 · 可控结构与公开工作流](docs/step86_results.md)**　99 个开发配置、9 种方法，两套构建与原 Full 逐步等价。高入度共享组新增排除 91 次，16 例的固定多窗均比单窗更慢。降低样本门槛可找回部分漏检，计时方向受顺序影响。保留 capacity 强对照。[分组图](docs/step86_effects.png) · [公开来源与转换](docs/step86_sources.md) · [协议](docs/step86_protocol.md) · [复核命令](examples/README.md#step-86-结构与公开工作流)

**[Step 8.8 · 英文投稿工作稿](docs/step88/paper.pdf)**　[图表与复现](docs/step88/README.md) · [等价性证明](docs/step88/proof_notes.md) · [证据索引](docs/step88/claims.md) · [投稿核对单](docs/step88/submission.md)。已完成审阅稿，未投稿。严格过载支持多窗额外判败。留出主组上，固定多窗慢于匹配单窗，自适应二级未启用。

**[Step 8.8a · 多窗检查成本与跨架构验证](docs/window_results.md)**　[英文补充稿](docs/window_addendum.pdf) · [分层结果](docs/window_tables.md) · [原始记录复算](examples/extension/README.md)。新增 74 个基础组、206 个配置。在高汇合主组，精简扫描相对原多窗的规划耗时在 Windows x86-64 和 Linux Arm64 分别降低约 5.28% 和 5.33%。两种扫描保留相同判败，尚无稳定超过紧单窗的证据。

**[Step 8.9 · 放置与整图模拟工期](docs/step89_results.md)**　[算法](docs/step89_algorithm.md) · [新留出协议](docs/step89_protocol.md) · [复算](examples/placement89/README.md)。组合策略相对原 Full 在通用图和同步图的工期分别缩短 3.50% 和 1.15%。风险项未证明有独立收益。公开工作流原带宽组接近持平，通用图规划耗时约为 Full 的 2.54 倍。旧剪枝与放置策略分别验证，原 Full 仍为参照。

**[Step 8.10 · 调度顺序与未来通信](docs/step810_results.md)**　[算法](docs/step810_algorithm.md) · [冻结协议](docs/step810_protocol.md) · [复算](examples/order810/README.md)。400 个独立留出配置中，六轮方案相对 Full 在通用图和同步图分别缩短 45.62%、53.64% 的模拟工期，规划耗时分别为 8.21、7.82 倍。原带宽公开组全部持平，同步组平均慢于最快可行单机。

**[Step 8.11 · 单机与动态回退](docs/step811_results.md)**　[协议](docs/step811_protocol.md) · [区间和最差案例](docs/step811_tables.md) · [复算](examples/adaptive811/README.md)。404 个新配置中，通用和同步两层相对 8.10 guard6 的模拟工期分别缩短 4.02%、11.00%。同决策下缓存与剪枝将宿主机调度耗时降低 39.03%、53.80%。移除纯 wave 导致通用单例最多退化 88.38%，未达到尾部控制目标。

**[Step 8.12 · 七候选与安全早停](docs/step812_results.md)**　[算法](docs/step812_algorithm.md) · [协议](docs/step812_protocol.md) · [附表](docs/step812_tables.md) · [复算](examples/diverse812/README.md)。在 384 个新合成配置上保留原六轮与单机。对完整七轮同评分方案，通用和同步的宿主机规划耗时分别降低 23.31%、36.62%。错序惩罚相对零门槛未显示稳定工期收益，最差一例退化 15.89%。

**[Step 8.13 · 关键链传播与单机保护](docs/step813_results.md)**　[算法](docs/step813_algorithm.md) · [冻结协议](docs/step813_protocol.md) · [区间与尾部](docs/step813_tables.md) · [独立复算](examples/critical813/README.md)。在新 384 例中，通用层相对七轮零门槛缩短模拟工期 2.24%，相对 8.12 缩短 1.30%，同步层对两者均未通过校正。关键链评分的完整与剪枝版同选，通用与同步层规划耗时分别降低 22.07%、38.13%。

**[Step 8.16 · 自适应 J 与 S](docs/step816_results.md)**　[规则](docs/step816_algorithm.md) · [协议](docs/step816_protocol.md) · [尾部风险](docs/step816_tails.png) · [复算](examples/gates816/README.md)。416 例保持 8.14、8.15 的决策。相对 8.14 的同批尾部改善。直接对 8.15 仅通用机架确认加速 0.80%，混合压力例最差慢 42.84%。

**[Step 8.15 · 低开销精确调度](docs/step815_results.md)**　[证明](docs/step815_algorithm.md) · [协议](docs/step815_protocol.md) · [配对区间](docs/step815_effects.png) · [复算](examples/bounds815/README.md)。384 例与 8.14 同选，通用、同步组宿主调度耗时缩短 9.69%、19.16%。保留 44 个减速配置。相对一次修正避免 12 次误选，未确认更快。

**[Step 8.14 · 多跳通信次序修正](docs/step814_results.md)**　[算法与安全条件](docs/step814_algorithm.md) · [协议](docs/step814_protocol.md) · [结果附表](docs/step814_tables.md) · [复算](examples/repair814/README.md)。在 384 个新合成配置中，机架 1,152 个多机计划的工期预测错误从 891 个降至 0。通用机架相对 8.13 和七轮零门槛缩短 0.359%、2.154%，同步机架未确认工期收益。相比 8.13 实际规划耗时分别增加 5.91%、31.38%。

**[Step 8.7 · 分组独立留出](docs/step87_results.md)**　先冻结再评测。65 个基础组、184 个配置、13 种方法，两套构建与原 Full 逐步等价。多窗比紧窗多排除 688 个候选，主组耗时更高。自适应相对仅下界只在 MSVC 高入度共享组通过预设标准，未胜过 capacity。[置信区间图](docs/step87_intervals.png) · [分层退化表](docs/step87_tables.md) · [归档与勘误](examples/step87/README.md) · [复算入口](examples/README.md#step-87-分组留出与区间复算)

**如何读结果**　HEFT 和 CPOP 用调用方提供的[有向带宽矩阵和发送端启动时间](docs/system_model.md#规划阶段的平均通信成本)做预测。评价以模拟器重放的 makespan 为准，宿主机调度耗时另计。[已有小图](docs/experiment_plan.md#预研与正式实验的边界)只用于验证思路。[冻结版本和输入](docs/step6_protocol.md)与[复现命令](examples/README.md#step-6-留出实验)可独立核查。模拟时间不代表真实集群实测。

## 先跑一次

需要 CMake 3.16+、支持 C++17 的编译器及相应构建工具。核心仅依赖标准库。以下命令从项目根目录运行，顶层 `CMakeLists.txt` 在这里。

### 本机 Windows · MSVC + Ninja

在 PowerShell 中执行。第一条命令在子进程内载入本机 VS 2022 Preview 环境，完成配置、编译和测试，无需改系统 PATH。

```powershell
cmd.exe /d /c 'call "C:\Program Files\Microsoft Visual Studio\2022\Preview\VC\Auxiliary\Build\vcvars64.bat" && cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_TRY_COMPILE_CONFIGURATION=Release && cmake --build build --config Release && ctest --test-dir build -C Release --output-on-failure'
.\build\hcds_tests.exe
.\build\hcds.exe
```

本机用 CMake 3.30.5 验证。默认试编译写入调试数据库时曾报 MSVC C1902，因此上面同时指定试编译与项目构建为 Release。已打开 x64 Native Tools 命令提示符时，可以直接分步执行下面的命令。

### 通用分步命令

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_TRY_COMPILE_CONFIGURATION=Release
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
```

Linux/macOS 下运行 `./build/hcds`。使用 Visual Studio 多配置生成器时，配置改用 `cmake -S . -B build-vs`，构建与测试也用 `build-vs`，运行 `.\build-vs\Release\hcds.exe`。不同生成器使用不同构建目录。CMake 3.16–3.19 可在构建目录内执行 `ctest -C Release --output-on-failure`。

预期 CTest 共 23 项通过。用 `ctest --test-dir build -C Release -R interval_calendar -V` 查看[处理器插空示例](cpp/tests/test_interval_calendar.cpp)，预期输出 `Earliest slot: [15, 19)`。 用 `ctest --test-dir build -C Release -R "schedule_diagnostics|step45_records" -V` 核对 [Step 4.5 诊断与记录](docs/step45_results.md)。

用 `ctest --test-dir build -C Release -R "joint_placement|step51_records" -V` 复核 [Step 5.1](docs/step51_results.md)。用 `python -B examples/summarize_step51.py build/step51` 汇总此次运行，`python -B -m pytest -p no:cacheprovider -q` 验证汇总脚本。

用 `ctest --test-dir build -C Release -R "sp_tca_heft|step52_records" -V` 复核每一级剪枝。`python -B examples/summarize_step52.py` 汇总 MSVC 参考计时，加 `--gcc` 切换 GCC，加 `--incremental` 比较相邻级别。[本机计时步骤](examples/README.md#step-52-多级安全剪枝)另列。

用 `ctest --test-dir build -C Release -R "tca_" -V` 复核[手算例](cpp/tests/test_tca_heft.cpp)和[候选差分](cpp/tests/test_tca_differential.cpp)。`tca_heft_demo` 向标准输出写出[计划与重放的 CSV](examples/tca_heft_trace.csv)。[示例说明](examples/README.md#step-44-计划与重放时间线)解释 Full 为何预测 15 s，固定槽序重放却要 17 s。

用 `ctest --test-dir build -C Release -R heft -V` 查看[HEFT 放置示例](cpp/tests/test_heft.cpp)，预期输出 `HEFT planned / ordered / mapping-only: 9 / 9 / 11 s`、`HEFT chain makespan: 3 s` 与 `HEFT insertion start: 0 s`。[手算时间线](docs/algorithm_plan.md#heft-放置与模拟回放的两个手算用例)解释了同一映射下的 2 s 差异。

用 `ctest --test-dir build -C Release -R "^cpop$" -V` 查看 [CPOP 回归](cpp/tests/test_cpop.cpp)。`CPOP Fig. 4(b) schedule length: 86` 核对论文的静态算例。`Memory chain CPOP / HEFT / FCFS / strict FCFS: 10 / 5 / 5 / 5 s` 来自[毕设模型的两任务反例](docs/experiment_plan.md#step-43-基线核验)。

用 `ctest --test-dir build -C Release -R task_rank -V` 查看[菱形图向上秩示例](cpp/tests/test_task_rank.cpp)，预期输出 `Upward ranks: 43 31 28 8` 与 `Upward rank order: 0 1 2 3`。

用 `ctest --test-dir build -C Release -R scheduling_cost -V` 可单独查看[平均成本示例](cpp/tests/test_scheduling_cost.cpp)，预期输出 `Average computation cost: 9 s` 与 `Average communication cost: 2.5 s`。原有 hcds 示例输出如下。

```text
Topological order: 0 1 2 3
```

试着交换 1 和 2。为什么顺序依然合法？先看[菱形图手算](examples/README.md)，再对照 [Kahn 算法](cpp/src/dag.cpp)。

在本机 PowerShell 运行 `.\build\hcds_processor_tests.exe` 和 `.\build\hcds_network_tests.exe` 可查看计算时间和两种消息的路径。预期 12000 MI 在 10000 MI/s 的处理器上耗时 1.2 s。网络测试以代码构造[合成拓扑](examples/basic_cluster/)，1024 bytes 经节点 1，104857600 bytes 经节点 2。五份 CSV 供手算与后续导入参考，当前不自动读取。详见[输入格式](docs/data_schema.md)。

## Step 4.1 · 从任务依赖生成映射

在[最小示例与测试](cpp/tests/test_fcfs.cpp)中查看 `simulate_mapping()`。从根目录运行 `ctest --test-dir build -C Release -R "^fcfs$" --output-on-failure` 验证。已有 DAG、处理器及网络时，调用方式如下。

```cpp
const auto plan = hcds::FcfsScheduler{}.schedule(dag, processors);
const auto result = hcds::Simulator{}.run(dag, processors, net, plan);
```

前三个独立任务的映射为 [0, 0, 1]。任务 1 等 P0 到 10 s，任务 2 可以在 P1 于 0 s 启动。加入第四个任务后，它需要 20 字节输入。按 1 byte/s、零时延传输，3 s 发送、23 s 到达，计算 1 s 后工作流在 24 s 结束。静态 FCFS 保证分配顺序，允许不同槽独立开工。详见[放置规则](docs/algorithm_plan.md)。

### 严格运行时 FCFS

包含 `hcds/fcfs_scheduler.h`，使用相同的任务、处理器和拓扑运行：

```cpp
const auto strict = hcds::StrictFcfsScheduler{}.run(dag, processors, net);
```

直接读取 `strict.tasks` 和 `strict.makespan_s`。队首等待空闲槽或输入时，后续任务都不能启动。仅重放处理器映射会丢失这个约束。

运行 `ctest --test-dir build -C Release -R strict_fcfs -V`。在[内存阻塞例](cpp/tests/test_strict_fcfs.cpp)中，将上例的第三项计算量改为 80 MI，只运行三个根任务。两版映射同为 [0, 0, 1]。静态版中第三项在 P1 上从 0 运行到 8 s，严格版中它要等第二项在 P0 启动，从 10 运行到 18 s。预期输出为 `Memory blocking example: static 15 s, strict 18 s`。

## Step 3 · 手算一次固定映射

构建后在 Windows 运行 `.\build\simulation_demo.exe`，Linux/macOS 运行 `./build/simulation_demo`。多配置生成器使用对应的 Release 子目录。对照[示例源码](examples/simulation_demo.cpp)，任务 0 先算 20 / 10 = 2 s。链路传输 100 bytes 用时 0.5 + 100 / 50 = 2.5 s。数据在 4.5 s 到达后，任务 1 再算 60 / 20 = 3 s。

```text
Task 0 on P0 ready 0 s, compute [0, 2) s
Task 1 on P1 ready 4.5 s, compute [4.5, 7.5) s
0 -> 1 (100 bytes)
Link 0 [2, 4.5) s, wait 0 s
Makespan = 7.5 s
```

`Simulator{}.run(dag, processors, topology, plan)` 接受按 TaskId 索引的 `plan.processor_for_task`。返回的 [SimulationResult](cpp/include/hcds/simulation_types.h) 按任务 ID 给出就绪、开始、结束与计算时长，按源任务 ID 和出边插入顺序给出路径与逐跳区间，并分别汇总计算、链路服务和等待时间。空图的四项指标均为 0。

单线程模拟时钟从 0 s 开始。每轮先收齐轮初已有的同刻完成事件，再按固定顺序预约当前跳、处理交付、更新就绪状态。每个空闲槽至多启动一个任务。仅传映射时按（就绪时间，任务 ID）选取。HEFT、CPOP 与两种拓扑对照的 `plan.execution_order` 固定每台处理器插空后的顺序，队首未就绪时该槽等待，实际启动可以早于或晚于预测。各槽在模拟时间上同时启动。零时长跳和零工作量任务产生的完成事件在同一时刻的下一轮处理，不抢占已启动任务。重复到这一时刻没有待处理事件为止。链路独占左闭右开区间，可插入空隙。详见[系统模型与 Step 3.1 审查记录](docs/system_model.md)。模拟器不选择处理器，不动态改路，也不模拟协议栈。

## 目录与阅读顺序

| 位置 | 阅读目标 |
| --- | --- |
| [cpp/src/main.cpp](cpp/src/main.cpp) | 看四个任务和四条依赖怎样构成一次分叉和汇合 |
| [cpp/include/hcds](cpp/include/hcds) | 理解 Task、Edge 和 Dag 的接口 |
| [cpp/src/dag.cpp](cpp/src/dag.cpp) | 跟踪入度和队列的变化，解释环检测 |
| [cpp/tests/test_dag.cpp](cpp/tests/test_dag.cpp) | 学会验证所有合法拓扑序都满足的性质 |
| [处理器集合](cpp/src/processor_set.cpp) | 先查内存，再计算执行时间，最后校验网络端点引用 |
| [网络拓扑](cpp/src/network_topology.cpp) | 用链路 ID 存邻接表，按消息大小求最短时间路径 |
| [路由测试](cpp/tests/test_network_topology.cpp) | 对照手算结果，检查方向、平行链路和并列路径 |
| [事件循环](cpp/src/simulator.cpp) | 观察同刻完成、预约和启动之间的顺序 |
| [集成测试](cpp/tests/test_simulator.cpp) | 跟踪共享瓶颈、传输等待和完全相同的重复运行 |
| [HEFT 放置](cpp/src/heft_scheduler.cpp) | 按向上秩选 EFT 最小的可行处理器，并允许插入已有空隙 |
| [两种拓扑对照](cpp/src/tca_heft_scheduler.cpp) | [接口和试排记录](docs/api_reference.md#16-两种拓扑对照)涵盖各可行处理器的预计时刻和 Full 获选的逐跳预约 |
| [CPOP 放置](cpp/src/cpop_scheduler.cpp) | 按双向秩确定关键路径，固定关键处理器，其余任务按插入式 EFT 选择。见[调用与结果字段](docs/api_reference.md#15-经典-cpop) |
| [examples](examples/README.md) | 手算、边界情形与练习 |
| [docs](docs/408_mapping.md) | 408 复盘、[研究问题](docs/research_problem.md)、[系统模型](docs/system_model.md)、[算法计划](docs/algorithm_plan.md)、[实验计划](docs/experiment_plan.md)、[接口速查](docs/api_reference.md) |

## API 约定

完整接口、参数单位、失败条件和调用示例见[接口速查](docs/api_reference.md)。下面只保留 DAG 构图时最常用的约定。

- `add_task(workload_mi, memory_demand_mb)` 返回从 0 连续分配的 ID。只读访问 `tasks()[i]` 和 `adjacency()[i]` 分别得到任务和它的出边列表。跨插入操作请保留 ID，容器扩容可能使元素引用失效。
- `add_dependency(from, to, data_size_bytes)` 检查两个端点，越界抛 `std::out_of_range`。自环和同向重复边抛 `std::invalid_argument`，修改数据量也不能重复添加。三个数值字段都必须有限且非负，违规抛 `std::invalid_argument`。
- 多节点环在整图检查时识别。`is_acyclic()` 返回布尔值，`topological_order()` 遇环抛 `std::runtime_error`。只需要拓扑序时直接调用后者即可，避免重复遍历。空图无环且顺序为空。
