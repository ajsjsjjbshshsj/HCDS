# 比赛复测工具

以同一份输入驱动 C++ 交互判题器和选手的两个系统管道。选手进程结束后，由附件的独立 Python 校验器从逐轮输出重算时间、显存、跨卡复制与依赖约束，再核对 V、D、C、F 和各卡显存峰值。只有两者一致的输出才被写入结果。无效输出立即终止脚本，并报告测试编号、方案和重复序号。校验脚本用 Python 断言，请勿加 `-O`。

## 运行

Linux、Python 3.10+、GCC C++17。原测试在 Ubuntu WSL、GCC 15.2、编译参数 `-std=c++17 -O2` 下运行，保留选手源码中的编译器指令。输入目录需包含原始 `Solution_optimized.cpp`、`huawei40-p4-experiment.zip`、`Solution_v2.zip` 和 `huawei40-p4-check.zip`。首次复测前应审阅这些附件。native.py 校验原件的 SHA-256，原解和待测提交包都要求根目录只有一个 Solution.cpp。比赛工具采用比赛分支 dc90a41 的 contest/huawei40。无需额外 Python 依赖。

在空目录执行。若使用其他路径，可通过环境变量设置。编译器和额外选项从 CXX、CXXFLAGS 读取。

```sh
tools=/path/to/bench
export HW40_INPUT=/mnt/f/Downloads
export HW40_CONTEST=/mnt/f/HCDS-huawei40/contest/huawei40
export HW40_CACHE="$PWD/.build"
python3 -B "$tools/compare.py" --mode originals --suite all --output originals.csv
python3 -B "$tools/compare.py" --mode originals --suite repeat --runs 2 --output repeat.csv
python3 -B "$tools/compare.py" --solution /path/to/Solution.cpp --mode candidate --suite all --output candidate.csv
python3 -B "$tools/compare.py" --solution /path/to/Solution.cpp --mode candidate --suite repeat --runs 2 --output candidate-repeat.csv
python3 -B "$tools/summarize.py" originals.csv repeat.csv candidate.csv candidate-repeat.csv --mode candidate --prefix candidate
```

compare.py 的 `--solution` 还可用提交 ZIP，`--flags=-DXXX` 可增加消融编译参数，`--only` 按正则表达式筛选 tag，`--suite` 可传 old、train、holdout、all 或 repeat。summarize.py 用 `--versus opt,exp,v2` 指定比较对象，默认即这三个原版，也能改为其他标签。汇总范围由候选覆盖的测试决定，缺少对应基线、输入哈希不匹配、原源码变动、分母变动、重复序号冲突均会报错。输出文件名要求此前不存在。缓存目录按编译器、参数和源内容复用编译结果，包含本地二进制，无需随实验资料分发。使用同一缓存目录的 compare.py 进程会等候同一把文件锁，避免计时重叠。

## 数据集

|suite|配置数|用途|
|---|---:|---|
|old|86|附件的 48 例 small、6 例 scale、8 例 memory、12 例 extra 和 12 例原 holdout。原附件名中的 holdout 不计入新增盲测。|
|train|12|12 种场景各一个新种子。|
|holdout|24|每种场景两个独立种子，测试编号以 test- 开头。保留到最终选型后使用。|
|all|122|前三项合集，每个程序运行 122 次。|
|repeat|12|预选 7 个 old、1 个 train、4 个新 holdout 各另外两次，重复序号从 2 开始。和 all 合并后共 146 次，仍是 122 个配置。|

输入使用附件中原始 cases.py 与 results.jsonl 还原 old 组。工作负载生成脚本 workloads.py 按 FAMILIES 中的顺序，train 种子为 730300 + 31 × 从零开始的场景序号，holdout 种子为 9601900 + 31 × 场景序号 + 第 0 或 1 次抽样。覆盖长链、宽分叉、汇合、一般 DAG、长短请求混合、单卡、极端异构、显存紧张与宽松、同时到达、波次、持续及稀疏到达。多套配置有意复用图和资源结构，不视为全都统计独立。不可从本地样本推断官方排行榜成绩。

## 指标与口径

- `V = D + C + F`，D 为总完成延迟，C 为最后完成时间，F 为最大首次启动延迟。base 用项目逐字基线，safe 用避免空等的参考实现，score 和 score_safe 分别为各自的 max(0, 2 − V / 参考成本)。逐字基线越过启动上限时 base 和 score 留空，相对得分仅在可用的子集上统计。题面未规定的并列顺序采用项目的确定性约定，结果并非官方分数。
- `cpu_s` 是 Linux wait4 只对当次选手进程统计的用户态和内核态时间之和，单位秒。15 秒墙钟保护用于拦截挂起，未在 1 秒 CPU 处强行终止。wall_s 包含通信等待，不能替代 CPU 时间。rss_kib 为 wait4 返回的峰值常驻集，单位 KiB，较小程序可能受 Python 启动器在 exec 前的占用影响。各计时均为本机值。
- `peaks` 是判题器与独立校验器共同确认的各卡显存峰值。prefix 统计最终一轮前下发的启动记录数，before_end 统计末次到达时已经完成的请求数。util 为模拟总节点时长除以槽总数与 C 的乘积。
- 对单个测试，先用 V 中位数，D/C/F 取相应中位次序的同一条记录。偶数次取两条中间记录的均值。cpu_s 用自身的中位数，最高 CPU 和峰值内存取任何一次的最大值。rel_range 为 (最大 V − 最小 V) / 中位 V。
- 对每个分组，每例等权。mean_change 为候选 V / 对照 V − 1 的算术平均，负数是改善。effect_D、effect_C、effect_F 为分项成本差除以同一分母 V 的平均，各分项相加等于 mean_change。wins 以候选 V 更低计，worst_change 为最差相对变化，mean_score_gain 以候选减对照计。repeated、分布组、同时到达和在线子组可能重叠，禁止相加当作独立样本数。
