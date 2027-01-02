# 实验课 1 · 手算一个菱形 DAG

先打开 [main.cpp](../cpp/src/main.cpp)。`add_task(100, 64)` 的参数依次是计算量（MI）和内存需求（MB）。`add_dependency(a, b, 1000)` 表示 B 依赖 A 的 1000 字节数据。图上括号内是任务 ID。

```text
           B(1)
         ↗      ↘
     A(0)        D(3)
         ↘      ↗
           C(2)
```

从左到右读，四条边是 A→B、A→C、B→D、C→D。先遮住下表，写出各点入度。入度只数前驱条数，不能把字节数相加。

| 刚处理的顶点 | 剩余入度 A B C D | FIFO 队列（左端先出） | 输出前缀 |
| --- | --- | --- | --- |
| 初始 | 0 1 1 2 | A | 空 |
| A | 0 0 0 2 | B C | A |
| B | 0 0 0 1 | C | A B |
| C | 0 0 0 0 | D | A B C |
| D | 0 0 0 0 | 空 | A B C D |

**停在第三行。** B 已经处理，为什么 D 还不能入队？因为 C→D 仍然存在，D 还欠一个前驱。代码里的 `--indegree[edge.to] == 0` 先减一，再判断是否恰好解除最后一条依赖。

## 两个推演

1. 交换 A→B 和 A→C 的添加次序。A 的出边按插入顺序访问，队列变成 C、B，得到 `0 2 1 3`。两种输出都合法，因为 B 和 C 之间没有依赖。它们能否同时运行，还得看处理器和输入数据。
2. 再假设加一条 D→B。A、C 可依次移除，随后 B 还等 D，D 还等 B。队列空了但只输出两个任务。此时 `is_acyclic()` 返回 `false`，`topological_order()` 抛出 `std::runtime_error`，消息为 `dependency cycle detected: no complete topological order`。

**自测**　把 A→B 的 1000 改成 0，B 能在 A 之前出现吗？不能。数据量影响未来的传输耗时，依赖边仍然存在。可查看 [zero_cost 测试](../cpp/tests/test_dag.cpp)。

# 实验课 2 · 同一对主机为什么会走不同的路？

[basic_cluster](basic_cluster/) 提供另一组菱形任务和合成集群参数。先按[字段说明](../docs/data_schema.md)区分任务编号、处理器编号和网络节点编号。假设把任务 0 放在处理器 0，2048 MB 小于容量 65536 MB，计算时间为 12000 / 10000 = 1.2 s。处理器 0、1 分别连接网络节点 0、3。

假设输出需要从节点 0 送到 3，令 D 为字节数。两条路径各经过两跳，逐跳存储转发意味着每一跳都要计入整份数据的发送时间。

| 路径 | 总时间公式（秒） | D = 1024 | D = 104857600 |
| --- | --- | ---: | ---: |
| 0 → 1 → 3 | 2 × (0.001 + D / 1000000) | **0.004048** | 209.7172 |
| 0 → 2 → 3 | 2 × (0.01 + D / 100000000) | 0.02002048 | **2.117152** |

**复试练习**　令两式相等，得到约 9090.91 bytes。小于这个值时，低时延路径更快。大于这个值时，带宽优势抵消了额外时延。试着解释为什么只按跳数无法决定选哪条路径。

测试直接构造相同的网络，修改 CSV 不会改变程序结果。两次查询互相独立，未模拟排队。

## 在 Windows 上验证

在 VS 2022 的 x64 Native Tools 命令提示符中进入仓库根目录。以下两种方式任选其一，分别使用独立构建目录。CTest 执行全部测试，最后一条命令单独显示网络测试的两行输出。

### Ninja 等单配置生成器

配置时选定 Release。可执行文件直接位于构建目录。

```bat
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_TRY_COMPILE_CONFIGURATION=Release
cmake --build build
ctest --test-dir build --output-on-failure
.\build\hcds_network_tests.exe
```

### Visual Studio 2022 多配置生成器

构建和测试时分别指定 Release。可执行文件位于 Release 子目录。

```bat
cmake -S . -B build-vs -G "Visual Studio 17 2022" -A x64
cmake --build build-vs --config Release
ctest --test-dir build-vs -C Release --output-on-failure
.\build-vs\Release\hcds_network_tests.exe
```

## Step 4.4 计划与重放时间线

从项目根目录按[构建说明](../README.md#先跑一次)完成编译。用 Ninja 时运行 `./build/tca_heft_demo > build/trace.csv`，Windows PowerShell 可用 `.\build\tca_heft_demo.exe | Set-Content -Encoding ascii build/trace.csv`。结果应与[样例 CSV](tca_heft_trace.csv)一致。[字段定义](../docs/data_schema.md#step-44-计划与重放输出)区分计划和重放、计算和逐跳记录。

[示例](tca_heft_demo.cpp)按 ID 0 到 4 建立 A、B、C、D、J。三个生产者的工作量为 8、8、16 MI，分别需要 1 MB。D 和 J 为 8、1 MI，均需 2 MB。三台 4 MI/s、1 MB 的处理器共用发送端，唯一的 1 MI/s、2 MB 处理器 P3 位于接收端。两条平行链路均为 1 B/s、零时延，静态选路固定选第一条。C→D、A→J、B→J 各传 2 B。

先按 `commit_index` 读 Full 的计划跳，再按 `start_s` 比较链路服务顺序。最后看 P3 的 `slot_index`。

| 记录 | 链路 0 的服务区间 | P3 的计算区间 | 工期 |
|---|---|---|---:|
| Full 规划 | A [2,4)、C [4,6)、B [6,8) | D [6,14)、J [14,15) | 15 s |
| Full 固定槽序重放 | A [2,4)、B [4,6)、C [6,8) | D [8,16)、J [16,17) | 17 s |
| 无排队对照重放 | A [2,4)、B [4,6)、C [6,8) | J [6,7)、D [8,16) | 16 s |

Full 先提交 C，后提交的 A 正好插进 C 之前。重放时 B 先于 C 申请链路，D 的输入到达从 6 s 延至 8 s。J 的输入虽提前到齐，仍需等待本槽的 D 完成。另用 `ctest --test-dir build -C Release -R "^tca_heft$" -V` 验证去掉 Full 槽序的对照，预期 `Full plan / ordered / mapping-only: 15 / 17 / 16 s`。

## Step 4.5 逐跳诊断

运行 `ctest --test-dir build -C Release -R "schedule_diagnostics|step45_records" -V`。在生成的 [cases.csv](step45/cases.csv) 中找 `three_w24`，按相同 case_id 过滤 [hops.csv](step45/hops.csv)、[inputs.csv](step45/inputs.csv) 和 [tasks.csv](step45/tasks.csv)。Full 在 13 s 结束，只改 X 后 J 与 X 同在 11 s 结束。再看 `three_w24_y30`，相同的改放没有提前 30 s 的终点。[诊断说明](../docs/step45_results.md)给出所有分组及选题依据。

## Step 5.1 竞争任务改放消融

运行 `ctest --test-dir build -C Release -R "joint_placement|step51_records" -V`，再运行 `python -B examples/summarize_step51.py build/step51`。也可省略脚本的目录参数读取[参考表](step51/)。在 [steps.csv](step51/steps.csv) 找 three_w18，联合评分为 11 对 11，持平保留。在 [pairs.csv](step51/pairs.csv) 查 suffix，再到 [runs.csv](step51/runs.csv) 比较完整槽序，解释为什么预计收益和整图结果相反。参见[逐项说明](../docs/step51_results.md)。

## Step 5.2 多级安全剪枝

先用 `ctest --test-dir build -C Release -R "sp_tca_heft|step52_records" -V` 检查等价性。若用 Ninja 或其他单配置生成器并已构建 Release，可另行完整计时。

```bash
./build/step52_ablation build/local52
python -B examples/summarize_step52.py build/local52
python -B examples/summarize_step52.py build/local52 --incremental
```

Visual Studio 多配置构建的程序路径为 `build/Release/step52_ablation.exe`。成功输出 `verified 229 cases x 4 variants vs Full` 和 `timed 5725 schedules`。请用新的输出目录，保留仓库中的[原始参考表](step52/)。

省略汇总脚本的目录参数读取 MSVC 记录，加 `--gcc` 读取另一份参考计时。在 [proofs.csv](step52/proofs.csv) 找 gap 的 P5，第二级仍完整试排，第三级将输入截止时间从约 8 s 收紧至 5 s，排除原 EFT 为 12 s 的位置。再查 late_tie，P4 在 P5 后试排，均为 10 s 时 P4 获选。参见[实验报告](../docs/step52_results.md)。

## Step 6 留出实验

[冻结协议](../docs/step6_protocol.md)对应 [c05ce1f](https://github.com/ajsjsjjbshshsj/HCDS/commit/c05ce1f8552f02b19ec82496d56bcad06265743f)。旧冻结摘要包含源码与 CMake 配置。下列历史复现命令需在 Step 8 前的匹配版本（如 f66f613）中运行，从仓库根目录构建。Windows 在 MSVC 开发环境中运行，其他平台使用 C++17 工具链。多配置生成器可将传给脚本的 build 改成 build/Release。

```bash
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_TRY_COMPILE_CONFIGURATION=Release
cmake --build build --config Release --parallel 5
ctest --test-dir build -C Release --output-on-failure --no-tests=error
python -B -m pytest -p no:cacheprovider -q
python -B examples/step6.py build check
python -B examples/step6.py build dev build/local-dev --verify-only
python -B examples/step6.py build holdout build/local-holdout
python -B examples/summarize_step6.py --input build/local-holdout --output build/local-summary
```

程序先核对 [源文件校验值](step6/frozen.json) 和[输入清单](step6/manifest.csv)。成功时应输出 `verified 1285 inputs, duplicates 0`，开发组 `verified 176 inputs, 17 methods`，留出组 `verified 880 inputs, 17 methods` 和 `timed 70400 fresh schedules`。每次使用新的输出目录。仅核验时加 `--verify-only`，不生成计时表。若版本与冻结源文件不一致，先在独立目录检出对应历史版本。不要覆盖历史清单或用新结果替换旧数据。

**从参考表复核。** 无需重新计时，Python 3.10+ 标准库足以重建统计。第一条默认汇总两套参考计时，并输出按配置分层的表格。第二条仅生成开发组的 A、B、C 与 primary 汇总。绘图另需 Matplotlib 和微软雅黑或 Noto Sans CJK SC 等中文字体。最后一条须有本地 Git 历史和 Ninja，独立编译 Step 5.2 和当前核心，预期 `verified 7040 plans and replays`。只读取旧版本，不切换分支。

```bash
python -B examples/summarize_step6.py --output build/paired
python -B examples/summarize_step6.py --split dev --overview --output build/dev-overview
python -B examples/plot_step6.py build/figures6
python -B examples/verify_step6_reference.py build/compare6
```

检查 [summary/prefixes.csv](step6/summary/prefixes.csv) 的 primary 行，reversed_cases 为 473，comparable 为 0。查 [holdout/events.csv](step6/holdout/events.csv) 中的 C_p3_heavy_tail_3，可复核后排任务从 [32,56) 移到 [102,126)。完整结论见[正式结果](../docs/step6_results.md)，字段见[数据说明](../docs/data_schema.md#step-6-配对实验输出)。

## Step 7 复核与排版

先在仓库根目录完成上节的冻结检查。下面两条命令只需 Python 3.10+ 标准库，默认只读。第一条用原始记录生成十张表，在内存中与已发布表核对。第二条检查演讲者备注、数据和演示文件。

```sh
python -B examples/rebuild_step7.py
python -B examples/build_step7_defense.py --check
```

预期 interventions=61、timeline=36、gap=1，逐页备注 11 条。另可导出到新的证据目录，避免覆盖参考记录。绘图需要 Matplotlib 及中文字体，默认 Microsoft YaHei，其他平台用 `--font "Noto Sans CJK SC"` 指定已安装字体。Word 排版使用 python-docx。生成论文时读取[源稿](../docs/step7/thesis.md)和同目录下已核验的三张图。参考 PDF 由 Word 导出，保留标题书签。演示文稿另见[复核与再生成](../docs/step7/defense/README.md#复核与再生成)。

```sh
python -B examples/rebuild_step7.py --output build/evidence7
python -B examples/plot_step7.py --evidence build/evidence7 --output build/figures7
python -B examples/build_step7_thesis.py --output build/thesis.docx
python -B -m pytest -p no:cacheprovider -q
```

对应[复核表字段](../docs/data_schema.md#step-7-复核表)、[原始计时](step6/holdout/)、[论文与反例](../docs/step7/README.md)。全部 C++ 验证仍须运行 CTest。逐例记录不能单独重现被筛掉位置的所有内部状态。

## Step 8.2 开发集公平计时

[结果和复现指南](../docs/step82_results.md) · [计时协议](../docs/step82_protocol.md) · [归档数据](step82/)

用 `python -B examples/verify_step82.py examples/step82/msvc` 和 `python -B examples/verify_step82.py examples/step82/gcc` 从封存记录重建。另开计时用 `python -B examples/step82.py build-step82 build-step82/local`，需单配置 Release 和新输出目录。该入口不接受留出种子。

## Step 8.3 寻路、缓存与试排早停

[结果](../docs/step83_results.md) · [安全证明](../docs/step83_safety.md) · [计时协议](../docs/step83_protocol.md) · [字段](../docs/data_schema.md#step-83-前置成本与消融) · [归档](step83/)

原有计时入口加 `--step83`，默认仍为 Step 8.2。需要单配置 Release。下例第一条仅运行三个小样本的审计，第二条执行 176 例完整实验，输出目录须为新目录。归档核验无需重新计时。归档所在版本可加 `--sources` 核对源码摘要。

```sh
build-step83/step82_experiment build-step83/example smoke --step83
python -B examples/step82.py build-step83 build-step83/new-run --step83
python -B examples/verify_step83.py build-step83/new-run/data --sources
python -B examples/verify_step83.py examples/step83/msvc
python -B examples/verify_step83.py examples/step83/gcc
```

最小示例应输出 `verified 3 inputs, 36 variants each`。另见[手算四输入例](../cpp/tests/test_step83_audit.cpp)，8 跳中完成第 6 跳时得到 13 s 的完成下界，严格晚于 12 s 的已知方案。

## Step 8.4 多时间窗与旧预约传播

[开发集报告](../docs/step84_results.md) · [配对协议](../docs/step84_protocol.md) · [扫描证明](../docs/step84_scan.md) · [字段表](../docs/data_schema.md#step-84-多时间窗数据) · [原始证据](step84/)

用同一个 Release 构建目录复现。Windows 下可在 MSVC x64 开发者终端执行。完整实验需单配置 Release，目录名不得与已有结果重复。前两条只核对小图和三例冒烟测试。完整实验按开发种子运行，不读取留出测量值。

```sh
build-step84/hcds_step84_tests build-step84/sample
build-step84/step82_experiment build-step84/smoke smoke --step84
python -B examples/step82.py build-step84 build-step84/new-run --step84
python -B examples/verify_step84.py build-step84/new-run/data --sources --export build-step84/new-run/summary
```

预期第一条生成 240 行位置记录和 48 行双跳前缀对照，不含表头。第二条输出 `verified 3 inputs, 44 variants each`。第三条建立每例 80 对比较。最后一条重建全部 U、验证统计，并新建 marginal.csv 和 witnesses.csv。仅复核已有归档时用 `python -B examples/verify_step84.py examples/step84/msvc` 或 `python -B examples/verify_step84.py examples/step84/gcc`。本阶段提交上可增加 `--sources`。

## Step 8.5 自适应安全剪枝

[结果与解释](../docs/step85_results.md) · [配对协议](../docs/step85_protocol.md) · [数据口径](../docs/data_schema.md#step-85-自适应剪枝数据) · [冻结参数](../cpp/src/adaptive_model.h) · [开发归档](step85/)

已有归档的复核只需要 Python 3.10+ 标准库。先由原始同前缀诊断重建 128 行分档表，再分别核对两套计时、逐位置机会和分组统计。本阶段对应提交可以加 `--sources`，后续版本复核历史归档时去掉该选项。最后一条绘图需要 Matplotlib 及中文字体，可用 `--font` 指定本机字体。

```sh
python -B examples/calibrate_step85.py
python -B examples/verify_step85.py examples/step85/msvc --sources
python -B examples/verify_step85.py examples/step85/gcc --sources
python -B examples/plot_step85.py build-step85/effects.png
```

在新的单配置 Release 构建上进行独立测量。使用原冻结表，不按本机时间重选开关。Windows 在已配置的 MSVC x64 开发者终端执行，其他环境使用独立构建目录。两套正式测量依次运行，不并行。下列最小示例中的 smoke 只跑三个图，不产生正式计时。

```sh
cmake -S . -B build-step85 -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_TRY_COMPILE_CONFIGURATION=Release
cmake --build build-step85 --parallel 6
ctest --test-dir build-step85 -C Release --output-on-failure --no-tests=error
python -B -m pytest -p no:cacheprovider -q
build-step85/step82_experiment build-step85/smoke smoke --step85
python -B examples/step82.py build-step85 build-step85/new-run --step85
python -B examples/verify_step85.py build-step85/new-run/data --sources
```

例中 smoke 预期输出 `verified 3 inputs, 64 variants each`。正式运行预期每构建 176 × 104 = 18,304 个逐例比较，其中每对正式计时 20 轮。缺失、分歧和不平衡会报错。低于分辨率的比较按协议单列。每个新目录包含 raw、data、summary。可通过 `python -B examples/summarize_step85.py examples/step85/msvc build-step85/rebuilt` 从归档重建含 cases.csv 的全部表。

如需观察校准随宿主机变化的敏感性，另建目录做同前缀微计时。生成程序拒绝覆盖已有路径。此步骤不会修改调度器或自动启用新参数。

```sh
build-step85/step85_calibration build-step85/probe-new.csv
python -B examples/calibrate_step85.py --generate build-step85/probe-new.csv --output build-step85/refit
```

预期检查 6,823 个可选位置并单独导出模型头文件、分档表和压缩记录。掩码可能随机器和噪声改变，不能覆盖原归档后沿用本轮时间或声称独立验证。

## Step 8.6 结构与公开工作流

[结构设计](../docs/step86_inputs.md) · [公开来源和转换样例](../docs/step86_sources.md) · [计时协议](../docs/step86_protocol.md) · [结果与限制](../docs/step86_results.md) · [字段](../docs/data_schema.md#step-86-结构与公开工作流)

在仓库根目录执行。只读复核不需要网络。计时走 Release，绘图另需 Matplotlib。源文件与本轮一致时使用 `--sources`。后续改动核心代码后验证历史数据可省略该选项。

```sh
python -B examples/workflows86.py
python -B examples/verify_step86.py examples/step86/msvc --sources
python -B examples/verify_step86.py examples/step86/gcc --sources
python -B examples/plot_step86.py build-step86/rebuilt.png
```

应验证 4 份源记录、每构建 1,386 项逐例对比、排除 0 项。原始输入含图、拓扑和排序参数。逐位置、计时及完整输入用 gzip 归档，其余表可直接查看。

```sh
cmake -S . -B build-step86 -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build-step86 --parallel 6
ctest --test-dir build-step86 -C Release -R step86 --output-on-failure
python -B examples/step86.py build-step86 build-step86/repeat --match examples/step86/msvc
python -B examples/verify_step86.py build-step86/repeat/data --sources
```

最小验证只需前三条。完整重跑要求新目录。Windows 在已初始化 MSVC 的终端中运行。两个系统分别构建，顺序计时，第二次可将 `--match` 指向首轮的 `data`。运行器先核对输入、等价性和位置记录，再独立启动两个计时进程。新目录下 `raw` 保存原始记录，`data` 保存压缩归档，`summary` 保存五张重建表。时间不应逐数相等。禁止用新测量覆盖历史表。

## Step 8.7 分组留出与区间复算

[冻结协议](../docs/step87_protocol.md) · [样本来源](../docs/step87_sources.md) · [统计定义](../docs/step87_statistics.md) · [重放格式](../docs/step87_replay.md) · [结果](../docs/step87_results.md) · [字段说明](../docs/data_schema.md#step-87-分组留出数据)

### 离线验证

使用 Python 3.10+，验证不依赖绘图库。两套目录均保存原始计时和完整输入。默认校验归档及重建，`--sources` 额外验证当前代码与记录时的冻结摘要。若后续版本已修改核心，省略此选项或切到冻结版本，并从保存结果的工作树提供归档路径。

```sh
python -B examples/workflows87.py
python -B examples/step87.py verify examples/step87/msvc --sources
python -B examples/step87.py verify examples/step87/gcc --sources
python -B examples/independent87.py examples/step87/msvc
python -B examples/holdout_opportunities.py examples/step87/msvc
python -B examples/holdout_opportunities.py examples/step87/gcc
python -B examples/report_holdout.py --check
python -B examples/plot_holdout.py build-step87/intervals.png
```

每个构建应得到 184 个配置、3,312 项逐例比较和 108 行分层比较。第二套统计程序只读输入、原始计时和待核对的统计表，检查逐例时间比、退化和主检验区间。它已在 verify 内调用，也可单独运行。绘图需 Matplotlib 与中文字体。

逐例漏检使用 [opportunities.csv 的重建程序](holdout_opportunities.py)。冻结版 outcomes.csv 的 missed 列作废，原因见[归档勘误](step87/README.md)。如需从新跑的数据重建，将 data 内文件及 summary 的 CSV 复制到同一新目录，在该目录上运行 `python -B examples/holdout_opportunities.py 目录 --write`。

### 构建与完整复跑

```sh
cmake -S . -B build-step87 -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build-step87 --parallel 6
ctest --test-dir build-step87 -C Release --output-on-failure --no-tests=error
python -B -m pytest -p no:cacheprovider -q
build-step87/step87_experiment examples/step87/public build-step87/catalog catalog
python -B examples/freeze87.py build-step87 build-step87/catalog
python -B examples/step87.py run build-step87 build-step87/repeat a4a68a6cc37f84d58db0ee16edad1eeef9b2c813
python -B examples/step87.py verify build-step87/repeat/data --sources
```

在 MSVC 开发者终端或已配置编译器的 Linux 终端执行，两个构建各用不同目录。最小 C++ 验证为 `ctest --test-dir build-step87 -R step87 -C Release --output-on-failure`，仅使用开发图。静态导出模式 catalog 不运行调度器。首次提交前已用 `freeze87.py` 的 `--freeze` 选项生成清单，后续只验证。run 需要含上述提交的 Git 历史，先检查已提交的源码锁和输入，再在新目录启动审计、两个独立计时进程和两套统计流程。保留 raw、data、summary。禁止覆盖参考目录，重跑不是新的独立抽样，耗时不应逐数相同。

## Step 8.8 论文复现与审阅材料

从仓库根目录运行以下命令。数据重建先校验两套封存的 Step 8.7 记录，再检查 5 张派生表。图表核验另查 2 张绘图表、3 个 TeX 表格、文献和图形指纹。均使用标准库。

```sh
python -B examples/paper88_data.py --check
python -B examples/paper88.py --check
python -B examples/paper88.py --package build-step88/review
```

[工作稿入口](../docs/step88/README.md)说明如何重编和逐页比对，另附[数字索引](../docs/step88/claims.md)、[英文补充说明](../docs/step88/supplement.md)和[归档重测协议](../docs/step88/reproduction.md)。不要用重测结果覆盖留出观测。

## Step 8.8a 多时间窗扫描和选择性准备

[复现说明](extension/README.md)给出独立 CMake 构建、离线工作流校验、两套正式环境及一个同机副本的原始记录复算。[研究结果](../docs/window_results.md)说明同一判败集合下的耗时收益与单窗对照的差别。保留 Step 8.7 与 8.8 的原始证据，另行统计扩展样本。

## Step 8.9 放置与整图工期

[Step 8.9 构建和复算](placement89/README.md)提供 suffix 示例、历史回归、独立清单、16 种策略及 [工期和额外调度成本](../docs/step89_results.md)。请将复测写入新的构建目录。

## Step 8.10 顺序与未来通信

[独立构建和归档](order810/README.md)包含 20 种方案、全量重放核对、配对统计和[退化关键链](../docs/step810_results.md)。本轮 100 个基础组已经用于验证。

## Step 8.11 单机与动态回退

[独立构建和复算](adaptive811/README.md)包含 27 种方案、逐轮审计和分组区间。[实验结果](../docs/step811_results.md)分别报告工期、最差退化、公开输入插补和六轮实现成本。

## Step 8.12 七候选与安全早停

[独立构建、旧三例与复算](diverse812/README.md)包含 29 种方法、七个引擎的逐轮截止核验与两种评分的等价性检查。[配对结果](../docs/step812_results.md)区分纯 wave、单机、错序惩罚和后继截止的贡献。

## Step 8.13 关键链风险与单机保护

[构建、手算图和独立复算](critical813/README.md)包含 40 种方案、四种传播视图和两进程计时。[实验结果](../docs/step813_results.md)区分预测自洽、选择损失、保护贡献及早停开销。

## Step 8.14 多跳通信次序修正

[独立构建、反例与复算](repair814/README.md)包含 49 法，核对传播、容量与路径证据、独立重放和实际规划耗时。[结果](../docs/step814_results.md)按拓扑分层，[附表](../docs/step814_tables.md)保留配对区间与退化。

## Step 8.15 低开销精确调度

按 [bounds815](bounds815/README.md) 独立构建。运行 test815 seal 复核 11 → 9 秒例，report815.py --check 从逐轮记录独立复算每项停止和 24 个正式对比，chains815.py --check 和 summary815.py --check 核对关键链及表格。保留 [8.14](repair814/README.md) 原入口，复测写新目录。

## Step 8.16 自适应检查

按 [gates816](gates816/README.md) 独立构建，执行 test816 threshold、test816 multihop 核对边界。用 dev816.py 复算旧图机会，report816.py --check、chains816.py --check、summary816.py --check 核对新图开关、证据、区组及结果表。正式归档只读。
