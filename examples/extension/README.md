# Step 8.8a · 多窗降本与跨架构复现

[研究结论](../../docs/window_results.md) · [冻结协议](../../docs/window_protocol.md) · [算法与边界](../../docs/window_algorithm.md) · [数据来源](../../docs/window_sources.md) · [分层统计](../../docs/window_tables.md)

本目录是原 Full、capacity、tight、fast 和两种新方法共用的独立实验构建。[提交 c6a906e](https://github.com/ajsjsjjbshshsj/HCDS/commit/c6a906e7096c5f10b29b2f916fae3f6fb0c52319)先冻结协议与源码。建表只使用了[清单](manifest.csv)中的静态信息。原 8.7 归档及其算法源码保持不变。8.8a 的输入和观察已使用，后续调参需另建独立留出。

## 仅读取归档

从仓库根目录执行。Python 3.10+，核验仅使用标准库。先从两类工作流的上游 JSON 重建输入，再分别从原始记录和时钟重建三个环境。每次 verify 核对 407,472 个可行位置、206 个配置、1,648 个配置内配对、32,960 对计时和 72 个分层结果。分析在终端打印统计数，失败即停止。

```sh
python -B examples/extension/workflows.py
python -B examples/extension/bench.py verify examples/extension/results/msvc
python -B examples/extension/bench.py verify examples/extension/results/arm
python -B examples/extension/bench.py verify examples/extension/results/gcc
python -B examples/extension/compare_ext.py --check
python -B examples/extension/report_ext.py --check
```

compare_ext 检查运行身份、锁、解压后输入、逐位置标志、完整计划与重放的一致性，重算事后诊断的互斥机会分层。report_ext 核对报告数字和快慢方向。去掉这两条的 --check 可重建 [opportunities.csv](results/opportunities.csv)、[scanner_differences.csv](results/scanner_differences.csv) 和 [window_tables.md](../../docs/window_tables.md)，不改原时钟。使用 Matplotlib 和 `python -B examples/extension/figure_ext.py` 重新出图。不同绘图环境可能改变字体和文件字节。

## 独立构建与最小测试

使用 Release、支持 C++17 的编译器、CMake、Ninja 和 Python 3.10+。在 Windows 的 MSVC 开发者终端或 Linux GCC 下执行，分别使用不同的构建目录。测试使用历史探针和专用小例，未调用新留出上的计时。

```sh
cmake -S examples/extension -B build-window -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build-window --parallel 4
ctest --test-dir build-window -C Release --output-on-failure
python -B -m pytest -p no:cacheprovider -q examples/extension
python -B examples/extension/bench.py freeze build-window
```

预期 compact_scan 和 extension_smoke 均通过。[两跳全枚举与 6,000 次构造](test_compact.cpp)调用原 Fast 和全枚举复核。smoke 包括 13 s 严格判败、12 s 平局和历史八输入图的两次 select 新增命中。冻结清单已经存在时，freeze 只比对，不会覆盖。

为避免破坏前期源码锁，[overlay.py](overlay.py)在构建目录生成枚举和分派的两个私有副本，使用精确的唯一锚点加入两种显式选择。其余文件直接编译原实现。原始树不会被改写。任意源文件漂移须先核查。[构建入口](CMakeLists.txt)与原项目的构建目录分开，不向默认算法注入新规则。

## 在另一台主机复测

另建目录。比如在 Linux x86-64 下使用 GCC 运行探索副本，MSVC 机器将 gcc 改为 msvc。arm 仅适用于 Linux AArch64，原 Arm64 记录来自[托管任务](https://github.com/ajsjsjjbshshsj/HCDS/actions/runs/52938244130)。独立复测仍属于已用图上的测量，不替代冻结结果或增加正式样本数。

```sh
python -B examples/extension/bench.py run build-window --host gcc --output build-window/new
python -B examples/extension/bench.py export build-window/new --output build-window/checked
```

运行目录必须事先不存在。驱动先核对冻结摘要和图，再运行完整审计及独立重放，最后才按两个进程的固定随机序列计时。失败会留下已写的内容。export 在完整复算后拷贝归档白名单。用 run.json 区分主机和提交，禁止把不同主机时长放入同一个配对。

## 记录定义

| 文件 | 口径 |
|---|---|
| [freeze.json](freeze.json)、[manifest.csv](manifest.csv) | 文件清单和 SHA-256 摘要。每行一个 case，group 为基础 DAG，family 是统计层，processors 为模拟处理器数。旧源文件经 Step 8.7 锁传递检查 |
| design.csv、dag.txt.gz | 实际输入、拓扑、种子、带宽、节点与有序边。design 内 public 在 manifest 中细分为 cycles 和 pypsa |
| positions.csv.gz | 每行一个位置。task、p、visit、winner 为任务、候选、访问序号、获选处理器。u、l、eft 为当时上界、下界、Full 实际试排完成时刻，单位 s。五个方法列为是否排除。sub 为 fast 的新增判败，gate 为 select 打包许可，used 为实际新增，remote 为远端正字节输入数，duration 为当前计算时长 |
| work.csv、totals.csv、replay.txt.gz | 逐方法工作量，仿真工期和等待总计，Full 完整计划与独立执行。峰值仅为所计容器容量，和主机计时一样允许跨构建不同。日历查询口径见算法说明 |
| clock1/2.csv、time1/2.csv.gz | 时钟正间隔与种子，原始轮次和两侧时间。单位 ns，轮号从 0 开始。相同输入两种方法的 A、B 方向不因执行顺序改变 |
| cases.csv、summary.csv | 逐配置中位时间比、分层区间、进程和顺序敏感性、退化和判定，详见[统计字段](../../docs/window_statistics.md) |
| run.json | CPU、架构、系统、编译器、Python、提交、二进制、锁与各记录摘要。原目录保留首次记录。MSVC 环境的 Python 返回空架构字符串，另按二进制 PE 头复核 |
| [opportunities.csv](results/opportunities.csv) | 事后机制诊断。feasible、ties、prepared、possible、added、kept 对应可行位置、持平、打包许可、授权且未被 tight 排除的上界计数、固定多窗新增、选择性保留。possible 包括数值回退，实际访问的共享链路桶数见 work.csv 的 shared。few_only 仅远端输入不足，loose_only 仅余量超过计算时长，both 两项均未通过。join 的处理器分层与父组有重叠 |

口径补充：许可是准备逐跳数据的条件，未选中仍需初始化外层桶及清理触碰过的链路。capacity 使用单独的非直接路径，其查询未纳入 queries 字段，不能将占位零当成零开销。只对照 tight、fast、compact、select 的查询数，所有方法的实际开销都进入计时。

## 并列项排查

[scanner_differences.csv](results/scanner_differences.csv)逐例列出两个 GCC 构建相对于 MSVC 计数不同的位置所在配置。两个 GCC 构建的列须相同。除容器容量外，仅 compact 的 windows 和 queries 允许同幅度改变。compare_ext.py --check 要求每个差异与归档完全吻合，不能新增、遗漏或把位置差异当作计数差异。

[tie_probe.py](tie_probe.py)在新的单配置构建目录中，为生成的调度器单独提供一个头文件副本，只改并列项的排序稳定性，执行 catalog、audit 两阶段。对照归档逐字节检查输入、位置和重放，不调用计时。两套工具链均可访问同一仓库时分别从根目录运行下列命令。独立机器可复制 untimed/work.csv 到相应目录后再比较。

```sh
# Windows x64 MSVC
cmake -S examples/extension -B build-probe -G Ninja -DCMAKE_BUILD_TYPE=Release
python -B examples/extension/tie_probe.py prepare build-probe
cmake --build build-probe --target window_study --parallel 4
python -B examples/extension/tie_probe.py audit build-probe msvc
# Linux GCC
cmake -S examples/extension -B build-probe-gcc -G Ninja -DCMAKE_BUILD_TYPE=Release
python3 -B examples/extension/tie_probe.py prepare build-probe-gcc
cmake --build build-probe-gcc --target window_study --parallel 4
python3 -B examples/extension/tie_probe.py audit build-probe-gcc gcc
python3 -B examples/extension/tie_probe.py compare build-probe build-probe-gcc
```

本次 MSVC 19.44 和 GCC 15.2 的改变行数分别为 0 和 5，比较得到 19766、410515。旧时钟、锁、归档和两套正式环境的报告未替换。补充稿用 `tectonic --untrusted --outdir build-ext docs/window_addendum.tex` 编译，须先有图表 PDF。
