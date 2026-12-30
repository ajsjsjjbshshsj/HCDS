# 哪些试排可以省去？与已有调度方法的对照

**可检验的贡献是保持指定调度器的决策。** 给定一个任务和已经提交的计算、通信日历，Full TCA-HEFT 逐个试排可行处理器。SP-TCA-HEFT 先问某个处理器即使获得最有利的通信时序，能否追平当前最早完成时间。只有能证明它必败时才省去试排。这个问题把三个容易混淆的目标分开了，即选择更好的映射、加快一次模拟，以及减少必须完成的模拟次数。

## 五项依据及其适用范围

| 文献与可核查位置 | 已有工作 | HCDS 的处理 |
|---|---|---|
| [1] [HEFT 与 CPOP 原文](https://disco.ethz.ch/courses/fs14/seminar/paper/Jochen/4.pdf#page=2)第 2、4 节，[作者机构书目](https://experts.arizona.edu/en/publications/performance-effective-and-low-complexity-task-scheduling-for-hete/) | 原模型计入通信成本，假设处理器间通信无竞争。HEFT 按向上秩排序，用插空后的最早完成时间选择处理器。CPOP 使用双向秩，选定关键路径并将路径任务共置。 | 保留两个经典基线。为单独检验排队估计的影响，另设与 Full 共用路径、排序和计算插空的无排队组。单看 HEFT 与 Full 的差异无法分离这些因素。 |
| [2] [Sinnen 与 Sousa 原文](https://www.academia.edu/13409154/List_scheduling_extension_for_contention_awareness_and_evaluation_of_node_priorities_for_heterogeneous_cluster_architectures)第 3 节的列表调度步骤，[作者机构书目](https://scholar.tecnico.ulisboa.pt/records/NZEi6Sj25FR4PXXegxhmKZbDJDIwggurYy4N) | 在寻找最早完成的处理器时，先把入边临时安排到沿途链路，再提交所选任务及其入边。 | 这是 Full 最直接的方法来源。HCDS 明确固定消息路径、逐跳存储转发和并列规则。传给模拟器的只有处理器映射与计算槽序。已选链路预约供后续规划，模拟时各跳重新申请。 |
| [3] [Baptiste 等原文中的区间检验与例子](https://pure.tue.nl/ws/files/2932572/Metis219020.pdf#page=15)，[作者机构书目](https://research.tue.nl/en/publications/satisfiability-tests-and-time-bound-adjustments-for-cumulative-sc/) | 在累积资源调度中，若区间内的必需资源消耗超过该区间的供给，就能排除可行性。论文还研究应检查哪些区间及如何调整时间界。 | 每条独占有向链路视为单位容量资源。项目只检查覆盖这条链路上本候选所有跳的一个窗口，扣除已提交预约。通过检验仍可能因空隙破碎而无法安排，故保留原试排。 |
| [4] [Shi 等出版页](https://www.sciencedirect.com/science/article/abs/pii/S0957417425040369)的摘要与引言 | 在 CPU–FPGA 共享总线系统上，MP-DCA 模拟动态竞争下的工作流工期，供两阶段优化算法使用。 | 这项工作说明加速竞争模拟已有先例。SP 保留完整试排器，减少调用次数。总线模型、比较基线和计时范围不同，两项研究的加速比不能直接排名。 |
| [5] [Sun 等期刊全文](https://www.mdpi.com/2076-3417/16/23/11641)第 4 节 | JS-MPR 先屏蔽不可行的任务与服务器组合，按 PEFT 估价排序，最多保留六组供后续推演。 | 先初筛再推演已有先例。SP 在同一个已选任务内筛处理器，不设固定名额。即便有很多候选，只要尚有追平可能，就保留完整试排。固定名额本身不能推出与全量枚举等价。 |

## 从容量必要条件到逐步等价

本项目把当前已试位置的最佳完成时间 `U` 用作临时上界。候选处理器计算用时为 `w`。要追平 `U`，所有输入到齐的时刻不得晚于 `U − w`。把这条要求沿固定路径反推，就得到每一跳的最晚结束时刻。对同一条链路，以最早释放和最晚结束为窗口两端，比较所需服务时间之和与窗口内的剩余空闲时间。计算槽上已有任务时，再向前查找能放下 `w` 的最后一个空隙，必要时收紧输入截止时间。三级检验分别利用无排队到达时间、链路剩余容量和计算日历。

一个能区分后两级的例子见 [gap 逐位置记录](../../examples/step52/proofs.csv)。上界为 10 s，计算需 2 s，输入在同一链路上共需 6 s。按最初的 8 s 截止时间，区间 `[2,8)` 恰好有 6 s，容量检查不能排除。处理器在 `[7,10)` 忙碌，计算最晚只能从 5 s 开始。此时 `[2,5)` 只有 3 s，已经足以证明该候选必败。未剪枝试排给出的实际完成时间为 12 s。

这一论证还需要两个实现约束。其一，可能打平时要继续试排，否则较小处理器 ID 的胜者可能被漏掉。其二，不确定的浮点边界按保守方向外扩，无法证明严格劣势时回退。候选临时预约相互隔离，赢家相同便会提交相同的预约。逐任务归纳即可保持下一步的规划前缀，再用相同映射和槽序独立重放。详见[逐级证明](../algorithm_plan.md#逐级等价性与数值保护)、[筛选实现](../../cpp/src/sp_tca_heft_scheduler.cpp)和[逐位置核验器](../../cpp/tests/verify_pruning.h)。

**证据有三条边界。** 第一，等价对象是确定规则下的 Full，不能推出全局最优。第二，只凭当前任务的完成时间无法排除有利于其他任务的改放，故此证明不覆盖[联合评分](../step51_results.md)。第三，层次越多未必越快。[正式实验](../step6_results.md)中，第三级仅在 800 张主组图中的 43 张上多排除合计 123 个位置，全部来自通用组。应报告各级相对前一级的额外收益与代价，不能把整体加速都归给最后一级。

## 书目与检索限制

1. Topcuoglu H, Hariri S, Wu M Y. [Performance-effective and low-complexity task scheduling for heterogeneous computing](https://doi.org/10.1109/71.993206). *IEEE Transactions on Parallel and Distributed Systems*, 2002, 13(3), 260–274.
2. Sinnen O, Sousa L. [List scheduling: extension for contention awareness and evaluation of node priorities for heterogeneous cluster architectures](https://doi.org/10.1016/j.parco.2003.09.002). *Parallel Computing*, 2004, 30(1), 81–101.
3. Baptiste P, Le Pape C, Nuijten W P M. [Satisfiability tests and time-bound adjustments for cumulative scheduling problems](https://doi.org/10.1023/A:1018995000688). *Annals of Operations Research*, 1999, 92, 305–333.
4. Shi H, Hu J, Xu H, Li J, Peng J, Wu H. [Dynamic contention-aware workflow scheduling on shared bus-based CPU-FPGA heterogeneous computing systems](https://doi.org/10.1016/j.eswa.2025.130421). *Expert Systems with Applications*, 2026, 300, 130421.
5. Sun L, Le W, Jia Z, Shi Y, Huang X, Zhao H. [Joint Task-Server Lookahead Scheduling for DAG Workflows in Heterogeneous Computing Power Networks](https://doi.org/10.3390/app162311641). *Applied Sciences*, 2026, 16(23), 11641.

本次在[前期调研](../adaptive_contention_research.md)基础上，组合检索 HEFT、processor selection、communication contention、list scheduling、pruning、lower bound、cumulative scheduling、candidate screening 和 scheduling overhead，核查原文相关段落、机构书目和期刊出版信息。第 4 项只采用出版页公开内容。此处为定向比较，未穷尽同义方法、学位论文和非公开实现。可据此说明本模型下的组合设计、等价性论证和实测效果，不据此断言学界首创。
