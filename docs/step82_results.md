# Step 8.2　逐步等价与开发集配对计时

**两套构建均选定 `capacity` 为后续强固定对照。** 在 160 个主组开发输入上，按轻量输出、无跨候选缓存的直接配对，Full 对 capacity 的调度时间比中位数分别为 MSVC **1.284**、GCC **1.108**。原三级 slot 又省去 20 次试排，但和 capacity 的直接时间比接近 1，且对执行先后敏感。16 个小图探针上，capacity 在两套构建中均全部减速。

[预先确定的协议](step82_protocol.md) · [原方法与查新](step81/README.md) · [MSVC 明细归档](../examples/step82/msvc/) · [GCC 明细归档](../examples/step82/gcc/) · [数据字典](#数据字典)

## 验证范围

- 只调度种子 6100、6101 的开发输入。A 为 96 个通用 DAG，B 为 64 个同步型 DAG，主组将两者合并且逐例等权。C 为 16 个单独的机制探针。来自相同基础图的配置相关，重复测量不会增加独立图的数量。未运行新留出集。
- 同一台 Intel Core i9-14900HX 上依次运行 Windows 11、MSVC 19.44、Release /O2 和 WSL2、GCC 15.2、Release -O3。两套构建分别统计。两进程最小观测时钟增量在 MSVC 均为 100 ns，GCC 为 11、13 ns。未固定核心或频率。环境、编译选项与摘要见 [MSVC](../examples/step82/msvc/run.json) 和 [GCC](../examples/step82/gcc/run.json)。平台与编译器同时变化，不能归因于编译器本身。
- 每构建 176 × 20 = 3,520 行端点核验。独立预审计与计时分离。按 Full 的实际候选完成时间，在 SP 的访问顺序上重建当时的上界 U。逐个核对每次严格排除、获选处理器、计算起止、计算槽序、路由、每跳预约、独立重放任务和传输。关闭审计的正式计时端点在每对结束后再比较获选计划、完整试排数和保留的明细，计时内不重放。
- 每构建 217,856 行逐位置记录，135,648 行实际试排明细。两构建解压后的上述两表以及端点核验表均逐字节相同。未发现不安全排除、误剪平局、获选或重放差异。MSVC 另从 [Step 8 前的 f66f613](https://github.com/ajsjsjjbshshsj/HCDS/commit/f66f6134528a9a2aa768fdbdc3776a0e9f2c2841) 独立编译旧核心，五种默认方法共 880 份计划、试排和重放序列化记录全部一致。
- 每构建 176 × 60 × 2 × 10 = 211,200 轮配对，两个构建合计 844,800 次正式调度，另做预热。每个输入、每对、每进程恰有 5 次 AB 和 5 次 BA。两套各 10,560 个逐例对照均有效，无缺失、失败或分辨率排除。

## 逐级对照

下表以主组 6,752 个任务为范围。54,016 个任务与处理器组合中内存不满足 4,704 个，不可达 0 个，实际可行 49,312 个。各 SP 级别都保留了 1,993 个到达时与 U 打平的位置。零时长、数值回退和不可达用例另由单元测试覆盖。

| 方法 | 本级新增排除 | 完整试排 | 完整试排涉及跳数 | MSVC 的 T(Full)/T(本级) | GCC 的 T(Full)/T(本级) |
|---|---:|---:|---:|---:|---:|
| Full | — | 49,312 | 182,016 | 1.0000 | 1.0000 |
| ordered | 0 | 49,312 | 182,016 | 0.9280 | 0.8473 |
| lower | 34,964 | 14,348 | 79,791 | 1.2484 | 1.0664 |
| capacity | 3,588 | 10,760 | 42,196 | **1.2837** | **1.1078** |
| slot | 20 | 10,740 | 42,066 | 1.2776 | 1.0988 |

仅排序使两套构建的 160 例都变慢。第一级贡献三级总排除的 90.65%。capacity 比 Full 少试排 78.18%，但各级准备下界时都已经处理了 101,887 个逻辑寻路请求和 182,016 个路径跳。已准备路径的费用并未随完整试排等比例消失。松窗检查 6,823 次，槽截止检查 3,235 次，仅 37 次实际收紧并再次查窗。这解释了为何应先研究前置成本和检查的边际价值。

**下表均为直接配对。** 每例取 20 个 `T(A)/T(B)` 的中位数，再跨例取中位数。比值大于 1 表示 B 更快。对两组与 Full 的中位比做除法不能重建两者的直接比较。四分位区间描述逐例离散程度，不是置信区间。

| 构建 | A / B | 中位比 [Q1, Q3] | B 快 / 平 / 慢 | AB / BA 各自中位比 | 顺序翻转 / 进程翻转 |
|---|---|---|---|---|---|
| MSVC | Full / capacity | 1.2837 [1.1801, 1.4984] | 160 / 0 / 0 | 1.2776 / 1.3071 | 3 / 0 |
| GCC | Full / capacity | 1.1078 [1.0103, 1.2949] | 130 / 0 / 30 | 1.0842 / 1.1313 | 19 / 12 |
| MSVC | lower / capacity | 1.0069 [0.9980, 1.0484] | 107 / 5 / 48 | 1.0113 / 1.0144 | 60 / 37 |
| GCC | lower / capacity | 1.0015 [0.9920, 1.0230] | 89 / 0 / 71 | 1.0022 / 1.0050 | 67 / 49 |
| MSVC | capacity / slot | 1.0000 [0.9961, 1.0034] | 79 / 4 / 77 | 1.0029 / 0.9977 | 104 / 85 |
| GCC | capacity / slot | 0.9984 [0.9944, 1.0037] | 73 / 0 / 87 | 0.9984 / 0.9987 | 109 / 80 |

按[选强表一](../examples/step82/msvc/winner.csv)与[选强表二](../examples/step82/gcc/winner.csv)固定 capacity，用于后续同口径直接配对。相对 Full 的选择得分最高，并不足以证明 capacity 在每台机器、每类输入上优于 lower 或 slot。Full 继续作为逐步等价性的唯一参照。

## 顺序、输出和缓存

![计时顺序翻转与明细生成开销](step82_effects.png)

每个输入的 AB、BA 分别有十轮。两方向中位比严格分居 1 两侧才算翻转。主组 lower / slot 的顺序翻转为 66、58 例，平衡中位比分别为 1.0068、0.9999。capacity / slot 在 MSVC 上若只留 AB，则会观察到 slot 略快，只留 BA 则相反。两次调用之间没有校验或输出，但先返回的结果仍占用内存。顺序、分配器和系统波动都有可能影响结果。不能将翻转数直接解释为缓存命中或某次差异的成因。

| 主组直接配对 | MSVC | GCC |
|---|---:|---:|
| Full 明细 / 轻量，无跨候选缓存 | 1.0293 | 1.0239 |
| capacity 明细 / 轻量，无跨候选缓存 | 1.0113 | 1.0109 |
| Full / capacity，双方明细、无跨候选缓存 | 1.3090 | 1.1126 |
| Full / capacity，双方轻量、无跨候选缓存 | 1.2837 | 1.1078 |
| Full / capacity，双方轻量、相同规划内缓存 | 1.4299 | 1.1246 |
| Full 自身无缓存 / 有缓存，轻量 | 1.3706 | 1.1416 |
| capacity 自身无缓存 / 有缓存，轻量 | 1.5849 | 1.1866 |

明细模式 Full 写入 49,312 条，capacity 写入 10,760 条。轻量模式均写入零条候选明细并保留获选结果。明细与轻量的差包含分配、写入和 SP 的排序，不含文件序列化。两侧开启同样的缓存后，Full 自身也明显获益。因此后续比较必须给 Full 相同的复用机会。本次只检验单次调度生命周期的缓存对照，未做免寻路排除、部分试排早停或多时间窗剪枝。图由[绘图脚本](../examples/plot_step82.py)读取两份分层表生成。

## 退化与下一步

- A、B 内 Full / capacity 分别为 MSVC 1.2343、1.3841，GCC 1.0582、1.1749。GCC 主组最小比值出现在 `A_layered0_rack_p12_d100_6101`，为 0.8762，配对差中位数 −180,263.5 ns。MSVC 主组最低为 1.0664。分层全表见 [MSVC](../examples/step82/msvc/groups.csv) 与 [GCC](../examples/step82/gcc/groups.csv)。
- 小图探针 C 的 Full / capacity 中位比仅 0.8850、0.7187，16 例在两平台均变慢。最小比值分别出现在 `C_p4_light_bare_6101` 和 `C_p4_light_tail_6101`，为 0.8311、0.6660。288 个可行位置经 lower 排除 88 个，其后两级无新增排除。该组不能与 A、B 合并作为选强依据。
- 事后按 slot 相对 lower 是否新增排除分组。有新增排除的 95 例中，lower / slot 为 1.0348、1.0160。其余 65 例仅为 0.9981、0.9943。这是事后诊断，不能让选择器偷看标签。
- **下一步 Step 8.3** 对照同缓存 Full 和 capacity，分别开关寻路前界、路径复用和部分试排早停。记录实际调用次数、处理跳数、缓存构建与回退。保持浮点边界、不可达和异常语义。禁止用未来的真实 EFT 决定当前检查。
- **给 Step 8.4 和 8.5 的上限**　slot 后仍有 623 个已存在 U 且完整试排严格落败的位置，涉及 7,548 跳。其中 613 个有共享链路。若只把原包络细分为整跳包含窗且不改变时间界，单跳独占链路没有额外选窗空间。这 613 个只是可继续调查的候选上限，完全不保证新检验能排除它们。469 个同时有多截止特征和上游旧预约。多截止依据同链路各跳剩余路径服务量不同，上游旧预约只说明某非末跳链路曾被预约，不保证实际阻塞。两项都只供分层。详见[机会统计](../examples/step82/msvc/profile.csv)。

所有时间结论限于本机、本轮开发输入与相应构建。模拟 makespan 逐例不变。未用重复轮次代替独立样本，也未据此声明论文目标达标。

## 如何复现

从仓库根目录运行。下列命令使用单配置 Release。Windows 在 MSVC x64 开发者终端中执行，GCC 使用独立构建目录和输出目录。只依赖 Python 标准库的重建可直接读取归档。完整单元测试另需 pytest 及既有实验依赖。跨版本核验需本地 Git 历史含 f66f613，绘图需要 Matplotlib 和中文字体。

```sh
cmake -S . -B build-step82 -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_TRY_COMPILE_CONFIGURATION=Release
cmake --build build-step82 --parallel 5
ctest --test-dir build-step82 -C Release --output-on-failure --no-tests=error
python -B -m pytest -p no:cacheprovider -q
python -B examples/verify_step6_reference.py build-step82/pre8-check --step82
python -B examples/step82.py build-step82 build-step82/new-run
python -B examples/verify_step82.py build-step82/new-run/data --sources --write-profile build-step82/new-run/summary/profile.csv
```

[运行入口](../examples/step82.py)要求全新的输出目录。先校验 Step 6 的输入清单与本次开发输入内容，按顺序启动审计、计时 1、计时 2。每个进程使用同一 Release 二进制。未压缩原始表在 raw，压缩归档和环境在 data，按输入重建的表在 summary。不要将两次运行混合，也不要断言新机器的纳秒值与归档相等。

只重算仓库记录可执行下列命令。最后两条命令输出逐例比值、配对差和分层汇总，目标目录需不存在。对以后源码变更后的历史数据回查，去掉 `--sources` 仍会验证原始表摘要。Step 6 的原程序指纹未更新，复现其完整冻结检查应使用 `c05ce1f` 的源树与相应构建，不能拿 Step 8 修改后的调度器冒充 Step 6 冻结版本。

```sh
python -B examples/verify_step82.py examples/step82/msvc --sources
python -B examples/verify_step82.py examples/step82/gcc --sources
python -B examples/summarize_step82.py examples/step82/msvc build-step82/check-msvc
python -B examples/summarize_step82.py examples/step82/gcc build-step82/check-gcc
python -B examples/plot_step82.py build-step82/effects.png
```

## 数据字典

[MSVC 归档](../examples/step82/msvc/)与 [GCC 归档](../examples/step82/gcc/)各自独立。CSV 均有表头。大表为 gzip 压缩的 CSV，空值表示不适用。计时为纳秒，计划和模拟时间为秒。

| 文件 | 粒度与字段 |
|---|---|
| `run.json`、`clock1.csv`、`clock2.csv` | 每构建一份环境记录，含编译器与优化选项、系统、CPU、进程标识、二进制及输入和源文件摘要。进程编号对应打乱种子、时钟周期与最小正读时增量 |
| `audit.csv` | 每输入 × 方法 × 输出 × 路由。可行候选数、实际完成试排数、保留明细数、各级排除、零时长或数值回退、任务数、获选传输和跳数、实际重放工期及核验状态 |
| `trials.csv.gz` | 五方法每个完成的候选试排，记录任务、处理器、输入到齐、开始和结束时刻。不同输出或缓存的明细经比较后只存一份 |
| `positions.csv.gz` | 四个 SP 级别的每个任务与处理器。prefix 为此前已提交任务数，visit 是任务内访问序号，均从 0 起。winner 为最终获选处理器。memory 和 unreachable 不计作剪枝。incumbent_s 是当时 U，lower_s 是下界，eft_s 来自原 Full。checks 按顺序记录 L 下界、C 松窗、S 槽截止、T 紧窗。末六列是容量证据 |
| `timings1.csv.gz`、`timings2.csv.gz` | 每行是一轮配对。pair 为该进程该输入的实际次序，round 为对内轮次。order 给出 AB 或 BA。a、b 是固定端点标签，a_ns 与 b_ns 始终与标签对应，a_trials 与 b_trials 是**实际保留明细数**，并非完成试排数。跨进程按输入与端点配对 |
| `profile.csv` | 按方法、负载、共享跳截止类型和上游旧预约分层。all 行含内存不足与不可达位置。其他截止行只含可行位置。routes 和 hops 是不计缓存复用的逻辑需求。kept_hops 是未剪位置的完整试排跳数。strict_kept 指已有 U 且完整试排仍严格落败。window_opportunities 另限于正常试排且有共享链路的严格败者 |
| `groups.csv`、`winner.csv` | 对每组汇总有效例数、缺失、分位数、顺序与进程差、方向翻转、最小比值及对应实例。better 表示 B 更快。extra 表示相对 lower 有新增排除。winner 按协议列出全部候选及选定者 |
| `cases.csv` | 从压缩原始表重建，无需重复存储。每例每对报告保留明细数、有效性、比值、纳秒差、两方向与两进程的中位比。order_delta 为同例 AB 减 BA，process_delta 为同例第一进程减第二进程 |

[计时驱动](../examples/step82_experiment.cpp) · [逐位置核验](../examples/step82_audit.h) · [统计规则](../examples/summarize_step82.py) · [独立重建](../examples/verify_step82.py)
