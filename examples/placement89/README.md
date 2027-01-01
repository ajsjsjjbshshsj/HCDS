# Step 8.9　放置质量的独立实验

[完整结果](../../docs/step89_results.md) · [冻结协议](../../docs/step89_protocol.md) · [算法](../../docs/step89_algorithm.md) · [冻结提交](https://github.com/ajsjsjjbshshsj/HCDS/commit/f3b43530f9180400251f78e7d4c41465b59f6cea)

## 复核存档

仓库根目录，Python 3.10 及以上。复算只需标准库。原始数据不需要在线获取。执行下列命令不会重新规划，也不会覆盖归档。

```sh
python -B examples/placement89/sources.py
python -B examples/placement89/report89.py --check
python -B examples/placement89/chains89.py --check
python -B -m pytest -p no:cacheprovider -q examples/placement89
```

预期重建 15 个来源、540 个配置、8,640 个运行结果、4,195 份不同时间线、10,905 个前缀比较、21,600 轮时钟和 1,029 个关键事件。report89.py 调用 verify89.py 验证输入、摘要、调度输出、前缀两案及计时平衡性。去掉两个 --check 可重建 tables。用 Matplotlib 执行 `python -B examples/placement89/figure89.py` 重画 PDF、PNG。图形文件受本地字体影响。

[源码锁](lock.json)包括原 C++ 源码、实际使用的旧头文件、来源、选择策略、驱动、协议和[清单](manifest.csv)。检查时把文本行尾规范为 LF，压缩文件核对原始字节。只接受归档中记录的冻结版本。原始 Git 提交与可执行文件摘要见[运行环境](archive/run.json)。上游和派生记录许可见[数据来源](../../docs/step89_protocol.md)。

## 构建与最小示例

C++17，CMake，Ninja，Release，Windows 在 x64 开发者终端执行。单配置命令如下。扩展独立构建，原 Full 的试排、预约和提交只编译一次。planner.cpp 在同一翻译单元引用原私有函数，CMake 排除其单独对象，未改变原目标或冻结源码。

```sh
cmake -S examples/placement89 -B build-89 -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build-89 --parallel 6
ctest --test-dir build-89 -C Release --output-on-failure
./build-89/study89 demo build-89/demo-local
./build-89/study89 development build-89/dev-local
```

六项 CTest 覆盖唯一槽、多任务、插空、持平、同前缀、扩展触发、PEFT 和历史干预。demo-local/runs.csv 中 suffix 的 full、joint、risk、both 依次为 13、15、13、13 秒。另一例 three_w24 的 joint 和 both 均为 11 秒，Full 为 13 秒。development 单列旧 6100/6101 及两张小图，共 178 例，只用于开发。

## 复跑原算法

新建空目录，禁止用 archive 作为命令目标。下列 catalog 和 audit 只核对确定性记录。另一个编译器需要独立构建目录。原实验的交叉复核用 MinGW GCC 16.2 和 MSVC 19.44，compare89.py 逐字节比较解压后的六张确定性表。其他工具链若有数值或输出差异，应先诊断再讨论结论。

```sh
./build-89/study89 catalog build-89/recheck examples/placement89/public
./build-89/study89 audit build-89/recheck examples/placement89/public
python -B examples/placement89/compare89.py build-89/recheck
```

仅需验证清单时执行 freeze。已有锁时只比对。重新计时用新目录，命令记录运行时 HEAD，独立复测不得替换报告和原档。Windows 把可执行文件名改为 study89.exe。run 需要 Git 工作区以及 Release 单配置构建，校验清单后按顺序启动审计和两个计时进程。

```sh
python -B examples/placement89/study89.py freeze build-89/study89 build-89/new-catalog
python -B examples/placement89/study89.py run build-89/study89 build-89/new-run
```

## 数据字典

下列均有实际记录作样例。除 *_ns、*_us、*_pct 外，时间用秒。任务、处理器和链路从 0 编号。case 为唯一配置，group 为基础组，family 为工作负载层。规划只能读取输入和当前前缀。所有重放、干预与计时表供事后分析。

| 记录 | 含义 |
|---|---|
| [public](public/manifest.csv) | source 为固定 Git 路径，source_sha256 为上游 JSON 原字节摘要。tasks、edges 为图规模，memory_imputed 为缺失内存补值数。上游原件用 gzip 存储。派生 txt 首行任务和边数，随后为 MI、十进制 MB，再后为源、目标及字节数 |
| [design](archive/design.csv)、[dag](archive/dag.txt.gz) | 种子、网络、尾任务类别、目标和实际 CCR、任务数、边数和处理器数。target=0 表示未调整。slot 的 seed 为参数序号，公开数据用 0 占位。dag 按 case 分块，rank 为静态带宽。task、edge、processor、nodes、link 见 [序列化器](../step86_study.h) |
| [runs](archive/runs.csv.gz) | 每配置每算法一行。trace 引用时间线。makespan、compute、service、wait、utilization 为工期、总计算、总链路服务、总等待与平均链路利用率。trials 为 Full 及八个候选的完整试排量，其他方法的零表示未采集。projections 为两案投影次数，rejected 为比较回退次数，compared 为可比步数，extended 为新增可比步数，ties、moved 为持平、改放步数，first 是按 Full 放置次序首个不同任务 ID |
| [decisions](archive/decisions.csv.gz) | x、j、keep、move 为任务和位置。extended 区分新增路径。后缀 0、1 为保留和改放。x、j、q、r、s 分别对应两任务预计完成、前缀联合值、风险项、实际比较值。pinned 是计入的唯一槽任务数，未开启风险的规则填 0。prefix 行只观察 Full，不提交 |
| [prefix](archive/prefix.csv.gz) | 同一个 Full 前缀的四种选择标志。keep_m 为原 Full 重放工期，move_m 仅在联合或风险建议移动时记录一次受控移动后的工期。未测时为空 |
| [trace](archive/trace.txt.gz) | case 后为时间线 ID。slot 记录槽序，fcfs 和 strict 无固定槽序。task 记录 ID、处理器、就绪、启动、结束。transfer 记录序号、两端、依赖下标、字节数、跳数、节点序列。hop 记录序号、链路、启动、结束、等待、申请轮。静态重放按时序复核链路，在线 FCFS 从绑定后申请，只检查可行性，保留原队首阻塞单测 |
| [time1](archive/time1.csv.gz)、[time2](archive/time2.csv.gz) | 每行一次直接配对，phase 为进程，round 从 0 编号，order 为 AB 或 BA，a_ns、b_ns 始终按算法名标识 |
| [effects](tables/effects.csv)、[coverage](tables/coverage.csv) | R 为工期比，low/high 是 95% 区间，adjusted 为调整区间，support 只在六项正式比较中填写。better/equal/worse 从 B 角度计数。median_delta_s 取 B−A。worst 按相对损失，most_loss 按绝对秒数。coverage 分开报告可比配置、未投影配置、决策数和资源指标。均为各层统计，子层和父层重叠 |
| [prefix 汇总](tables/prefix.csv)、[cost](tables/cost.csv) | extra 为是否扩展。veto/new 分别是风险撤销和新增的移动。cost 取逐配置两侧时钟中位数，median_R 为 A/B 中位比，翻转列表示按顺序和进程分别计算时，方向严格相反的配置数 |
| [critical](tables/critical.csv) | 每行一个决定完工的计算段 t 或通信段 h。resource 为机器 p 或链路 l。cause 是依赖、槽序、共享链路或时间原点。若并列，优先依赖，再按事件标签，不保证链唯一 |
