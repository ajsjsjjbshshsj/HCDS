# 自适应链路竞争感知调度的相关工作

原检索日期为 2026-12-17。按[项目规划书](project_plan.md#开发顺序与验收)，本文对应 **Step 5.2 安全剪枝辅助研究**。下文的手算与整数穷举只检验数学条件。C++ 的[实现和分级实验](step52_results.md)已另行完成。Step 4.5 的汇合等待诊断、Step 5.1 的放置研究及其查新要求见[算法计划](algorithm_plan.md#step-45-通信顺序与汇合等待诊断)。

## 问题边界

已有工作涉及静态试排、运行时调整、快速竞争模拟和候选筛选。这里专门研究 **在原 Full TCA-HEFT 的一次放置决策中，哪些处理器可以跳过逐跳试排，同时保持选择和预约不变？** 固定路由、插空和比较规则，考察节省的试排时间能否抵消筛选成本。

主线候选允许改变放置。例如[慢机案例](experiment_plan.md#例二-相同-ccr-下的共享与独立末跳)中，生产任务自身更晚完成，汇合任务却可能提前。下文基于当前任务 EFT 的剪枝条件不能直接用于这类目标。

检索组合包括 DAG、HEFT、communication contention、list scheduling、candidate screening、pruning、lower bound、CCR threshold，以及“异构 DAG、链路竞争、动态、剪枝”。另追查单机调度下界。以下为定向检索，部分出版页只开放摘要和引言，不能据此断言首创。

## 与现有方法逐项对照

| 已核对材料 | 已有机制 | 对 HCDS 的含义 |
|---|---|---|
| Topcuoglu 等，2002，[HEFT 和 CPOP 原文](https://disco.ethz.ch/courses/fs14/seminar/paper/Jochen/4.pdf)，§2、§4 | 假设处理器间通信无竞争，HEFT 使用向上秩和插入式最早完成时间选择 | HEFT 已考虑通信耗时。要隔离排队估计的贡献，应另设保留路径服务时间的对照。 |
| Sinnen 与 Sousa，2004，[出版页](https://www.sciencedirect.com/science/article/abs/pii/S0167819103001716)及[全文](https://www.academia.edu/13409154/List_scheduling_extension_for_contention_awareness_and_evaluation_of_node_priorities_for_heterogeneous_cluster_architectures)，§3.1–3.3 | 为各处理器临时安排入边通信，选择最早完成者并提交对应预约 | Step 4.4 的 Full 是该思路在 HCDS 的模型适配。固定 HEFT 排序，按消息大小选择静态路径，逐跳完整存储转发。规划预约只用于预测，模拟链路由事件重新申请。 |
| Teller，2008，[俄亥俄州立大学博士论文](https://etd.ohiolink.edu/acprod/odb_etd/ws/send_file/send?accession=osu1211985748&disposition=inline)，摘要及 §4.5.1 算法 5 | CA-HEFT 更新受片上网络竞争影响的任务时间，向后继传播。CADS 在运行时调整计划 | 选择性地重算受影响任务已有先例。区分“哪些已排任务受影响”和“哪些候选处理器无需评估”。 |
| Yousaf 等，2014，[Network-Aware HEFT Scheduling for Grid](https://onlinelibrary.wiley.com/doi/10.1155/2014/317284)，§5.3 | 识别共享瓶颈，按并行流竞争估算传输时间 | 单凭路径重叠检测难以支撑原创性。其 TCP 吞吐量模型与链路独占假设不同。 |
| 景维鹏等，2016，[多DAG工作流在云计算环境下的可靠性调度方法](https://journal.xidian.edu.cn/xdxb/CN/abstract/abstract12305.shtml)，期刊摘要 | 结合虚拟机间通信竞争、主副版本最早完成时间和多工作流动态分层 | “动态”涉及可靠性与公平性，不能直接解读为按任务切换竞争估计精度。 |
| Wang 等，2020，[Communication Contention Aware Scheduling of Multiple Deep Learning Training Jobs](https://arxiv.org/pdf/2002.10105)，预印本 | AdaDUAL 研究有竞争的训练通信何时允许并发，Ada-SRSF 结合多作业调度 | 自适应调度训练通信已有先例。HCDS 中同一有向链路独占，无法直接照搬允许并发的策略。 |
| Chaudhary 等，2026，[DSHSN](https://www.sciencedirect.com/science/article/abs/pii/S1570870525003324)，出版页摘要及引言 | 离线联合选择异构终端和消息路由，处理交换端口冲突 | 联合调度已有先例。HCDS 固定路径，可单独研究候选评估的开销。 |
| Shi 等，[CPU–FPGA 共享总线调度](https://www.sciencedirect.com/science/article/abs/pii/S0957417425040369)，出版页摘要及引言 | 通过 MP-DCA 加速动态竞争下的完工时间估计，用于两阶段搜索 | 快速模拟已有先例。这里关心在独占链路模型中能否直接省去部分模拟。 |
| [Joint Task-Server Lookahead Scheduling for DAG Workflows in Heterogeneous Computing Power Networks](https://www.mdpi.com/2076-3417/16/23/11641)，2026，§4.1、§4.3 | JS-MPR 用 PEFT 初筛，保留至多六个任务与服务器组合做剩余 DAG 推演 | “先粗筛、再昂贵模拟”也有先例。固定候选数量与按下界排除必败候选的保证不同。 |

## 下界的已有理论基础

[埃因霍温理工大学收录的调度文献](https://pure.tue.nl/ws/portalfiles/portal/75903219/505541.pdf#page=8) §3.1.2 式 (11) 给出单机松弛下界。对同一资源的任意非空操作集合，最早释放时刻的最小值、处理时长之和、后续时长的最小值三者相加得到下界。将同一有向链路视为单机，即可借用这一思路。公式本身已有先例。

值得进一步核验的组合是，将已提交的链路预约、汇合输入的剩余路径和处理器可插入区间一起用于候选淘汰，检验它能否在保持全量试排决策的同时节省实际调度时间。本次查到的材料没有充分证据判定该组合具有学术首创性。

[Baptiste、Le Pape 与 Nuijten 的累计资源调度研究](https://pure.tue.nl/ws/files/2932572/Metis219020.pdf#page=2) §2 讨论了时间区间内的资源需求与可用容量。下文借用其中的必要条件。单机下界、容量检查和先粗筛再精评均有先例。尚需查新的是将处理器可插入的最晚起点转换成多跳输入的截止时间，用于保持当前放置决策的逐候选剪枝。未找到足够证据说明已有论文采用完全相同的组合，也无法排除同类方法。

## 建议的研究假设与算法

考虑汇合任务 i。即便两条输入共享链路，若排队后仍能赶上同一计算空隙，竞争也未必改变处理器选择。全图 CCR 描述平均比例，不能回答一次候选试排能否改变结果。建议保留 [Full TCA-HEFT 对照方案](algorithm_plan.md#full-tca-heft)的任务顺序、固定路径、入边顺序和插空规则，以对所有可行处理器做完整试排的版本为参照。比较键统一设为 (预计完成时间 EFT, 处理器 ID)，旧预约不移动，失败的候选试排无副作用。

1. **无排队下界。** 对每个可行处理器 p，从各前驱计划完成时刻起累加路径服务时长，取最晚到达时间。将它代入处理器日历找第一个够长的空隙，得到乐观完成时间 L(p)。从 L 最小者开始完整试排，得到当前最好完成时间 U。之后 L(p) > U 的候选直接跳过。内存不足或正字节输入不可达的候选预先排除。若无可行映射，单列失败。
2. **由计算空隙反推通信截止时间。** 令 S(p,U) 为 p 的日历中能连续运行 w(i,p) 秒且在 U 之前或恰好 U 完成的最晚起点。对每段空隙 [a,b) 取 min(b,U) − w，保留不早于 a 的值再取最大。没有这样的起点则跳过。零时长计算按参照版本的规则处理，遇到不确定的边界回退到完整试排。
3. **只检查有希望排除候选的链路。** 对同一有向链路 ℓ 的每个输入跳 j，令 rⱼ 为前驱完成时刻加上到达该跳前的最短无等待服务时间，dⱼ 为 S 减去该跳之后固定路径的服务时间，tⱼ 为本跳服务时间。若要追平 U，这一跳必须完全落在 [rⱼ,dⱼ) 内。先只检查一个覆盖该链路所有相关输入跳的窗口 [min rⱼ, max dⱼ)。若 Σtⱼ **严格大于** 窗口长度减去已有预约在窗口内的占用时长，则排除 p。更强的可选版本检查若干子窗口，每个窗口只累计其可用时间窗完全包含在其中的跳。每次只检查一条链路，不能将不同链路上的等待直接相加。
4. **回退与提交。** 未被排除的候选继续完整试排，更新 U。保留所有可能打平的候选，按统一比较键决定最终赢家，只提交该方案。此处借助的是[已有预约表](../cpp/src/link_reservation_table.cpp)的区间语义，规划端使用 [IntervalCalendar 的只读查询](../cpp/src/interval_calendar.cpp)，模拟器保持原有实现。

**为什么这个条件安全？** 在固定旧日历上，额外等待不会让最早可行计算起点提前。若 p 的实际试排完成时间不超过 U，计算必然至迟在 S 开始。固定路径与逐跳存储转发要求每个输入跳满足上述时间窗。因为链路独占，这些跳的服务总量不可能超过窗口剩余容量。违反任一必要条件即可淘汰。通过检查仍可能因碎片或跨跳依赖而失败。保留等号和相同的并列规则，每步选出的处理器及其预约与全量版本相同，归纳可得整个静态计划一致。

结论限于上述数学模型和准确算术。C++ 的 double 加减顺序会影响边界，需用保守的区间界或回退完整试排，不能随意用容差修改比较顺序。若引入动态改路、挪动旧预约或带宽共享，需要重做证明。当前 [SimulationPlan](../cpp/include/hcds/simulation_types.h) 传递映射与可选的槽内执行顺序，[事件模拟器](../cpp/src/simulator.cpp) 在运行时逐跳申请资源。计划 EFT 可以与模拟值不同，等价性仅相对指定参照算法，不保证全局最优。

### 手算例子

当前 U = 10 s。候选 p 需要计算 2 s，处理器在 [7,10) 已被占用，因此最晚必须在 5 s 开始。两份输入最早 1 s 到达同一末跳，各需 2 s，链路在 [2,3) 已被占用。忽略等待时两份输入各自最早 3 s 到齐，基础下界无法淘汰 p。检查 [1,5) 可发现只剩 3 s 空闲，而需要 4 s。该候选无需试排。若只用 U − 2 = 8 s 作为输入截止时刻就会漏掉这次剪枝。

### 成本与消融

记 P 为候选数，m 为单个候选的输入总跳数上界，K 为单个日历的区间数上界，F 为一次完整试排的成本上界，R 为实际完整试排数。假设路径已缓存，按稠密链路 ID 用临时数组只重置访问过的项。每条链路检查一个窗口，顺序扫描时附加开销上界为 O(P log(P+1) + P(m+1)(K+1))，另加 O(RF)。日历密集时可用区间索引。最坏 R = P，筛选反而增加开销。多窗口版本需要另计枚举成本。

| 对照 | 要验证的问题 |
|---|---|
| 拓扑无排队对照与 Full TCA-HEFT | 保持任务排序和路由规则相同，显式估计竞争何时有益？静态 FCFS、HEFT、CPOP 和主候选参加调度质量比较，严格运行时 FCFS 单列 |
| 仅无排队下界，加链路容量但用 U − w，再用真实空隙反推 S | 逐项增加判断后，额外剪掉多少候选，能否抵消查询成本？ |
| 另列的近似对照，如按 CCR 切换或固定保留前 k 个候选 | 近似策略省下多少时间，会改变多少决策？原 Full、主候选和等价剪枝只用全图 CCR 给负载分组。 |

按[实验计划](experiment_plan.md#step-51-与-step-52-验收)固定种子并配对比较。交叉改变入度、路径重叠、到达时间差、日历碎片和处理器数，纳入高 CCR 无冲突与低 CCR 局部拥塞。逐步核对原 Full 和剪枝版的获选处理器、计划起止、槽序、计算与链路预约，再比较全部模拟记录和 makespan。任何不一致先作为错误定位。零差异后，再报告完整试排次数和包含筛选、回退在内的宿主机调度耗时。

## 附录 · 两输入单链路的独立穷举检查

仅作数学规则自检，未运行 HCDS 调度算法。时间均为整数秒。两份输入的最早释放时间为 a、b，服务时长为 x、y，只有一跳，链路已占用 [k,k+1)，计算槽已占用 [h,h+3)。穷举每个整数计算起点和两种传输顺序下的所有整数起点，独立判定是否存在能在 U 以内完成的方案，包含刚好打平。Python 3 标准库即可复现。

```python
from itertools import product

def free(start, length, busy, size):
    return start + length <= busy or start >= busy + size

counts = [0] * 6
for a, b, x, y, k, h, U, w in product(
        range(4), range(4), range(1, 4), range(1, 4),
        range(8), range(8), range(4, 11), range(1, 4)):
    starts = [z for z in range(U-w+1) if free(z, w, h, 3)]
    S = max(starts, default=-1)
    r = min(a, b)
    def capacity(end):
        return end - r - int(r <= k < end)
    basic = max(a+x, b+y) > S
    extra = not basic and capacity(S) < x+y
    possible = any(
        free(i, x, k, 1) and free(j, y, k, 1) and free(i, x, j, y)
        for z in starts for i in range(a, z-x+1) for j in range(b, z-y+1))
    flags = (True, basic, extra, extra and capacity(U-w) >= x+y,
             possible, possible and (basic or extra))
    counts = [n + int(flag) for n, flag in zip(counts, flags)]
print(counts)
```

本次输出为 `[193536, 96144, 26763, 7599, 65129, 0]`。依次是总案例数、基础下界排除数、容量检查额外排除数、其中依赖实际空隙收紧截止时间的数量、存在可行方案数、被误排除的可行案例数。枚举分布是人为设定的，不能据此推断典型剪枝率、实际加速或多跳浮点实现的正确性。
