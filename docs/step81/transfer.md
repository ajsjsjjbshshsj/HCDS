# 跨领域对照　什么证据可以迁移

[返回 Step 8.1](README.md) · [容量判据](windows.md) · [自适应选择](adaptive.md)

这组论文分别检验三种说法。只计完整落窗的需求、把端点作为候选窗口、在前面几级放行后再估计下一次检查的价值，都能在其他领域找到先例。下表的复杂度和评价对象限于原论文，最后一列为本项目分析。

| 编号与原文定位 | 模型与判据 | 原文保证、复杂度和计时对象 | 对 Step 8 的限制 |
|---|---|---|---|
| X1　Pellizzoni、Lipari，2005，Real-Time Systems 30，105–128。[Feasibility Analysis of Real-Time Periodic Tasks with Offsets](https://retis.santannapisa.it/~lipari/papers/rtsj_pellizzoni_lipari_edf_offsets.pdf#page=4) §3 开头、§3.1 引理 1、§5 | 单处理器、可抢占、带偏移周期任务。区间需求函数汇总释放和截止均落入窗口的作业执行量 | §3.1 明确将所引 EDF 判据归于 Baruah 等。本文另给伪多项式充分检验。§5 比较合成任务集通过情况，不能代入候选试排耗时 | 说明“窗口里只数来不及挪走的整份工作”有独立先例。共享链路不可抢占，逐跳存在先后约束，区间检验通过不能据此承诺 Full 可行 |
| X2　Yao、Demers、Shenker，FOCS 1995。[A Scheduling Model for Reduced CPU Energy](https://perso.ens-lyon.fr/loris.marchal/scheduling/Yao-FOCS95-Energy.pdf#page=2) §2、§3 两个定义、定理 1 与 Optimal-Schedule 后说明 | 可调速单机，按完整落窗工作量除以窗长定义强度。最大强度可在释放与截止端点中取到 | 离线目标为凸功耗模型下的能量最小化。原文 §3 述及线段树实现 O(n log² n)，略去实现细节。此处只采纳端点论证，未核验此复杂度的独立实现或测时 | 单位速率下，正长度窗口强度超过 1 即过载。原论文的调速、递归压缩与已占链路剔除须区分。容量为零时直接比较需求与容量，避免除零 |
| X3　Babu、Motwani、Munagala、Nishizawa、Widom，SIGMOD 2004。[Adaptive Ordering of Pipelined Stream Filters](https://web.cs.wpi.edu/~cs525/f06s-EAR/cs525-homepage_files/LITERATURE/adaptive-filter-ordering-sigmod04.pdf) §3、§4 定义 4.1、§4.1、§9，另见[机构书目](https://scholars.duke.edu/publication/758519) | 流水过滤器可能相关。在通过前面各级的记录中，按条件丢弃率与单次花费之比排序 | 固定过滤器语义下调整顺序。监测贪心条件只需 O(n²) 项选择率统计，这不是总处理时间界。§9 在 STREAM 上比较处理开销、收敛和在线维护代价 | 支持使用到达本级的分母，须测统计成本。HCDS 固定检查顺序、可省略检查并回退 Full，上界也随候选改变。不能移用该文排序近似保证 |
| X4　Demassey、Artigues、Michelon，INFORMS Journal on Computing 17(1)，2005，52–65。[Constraint-Propagation-Based Cutting Planes: An Application to the Resource-Constrained Project Scheduling Problem](https://sofdem.github.io/art/demassey05ijc.pdf) §4.1、§4.2、§6 表 1，[出版记录](https://doi.org/10.1287/ijoc.1030.0043) | 资源受限项目调度。给定工期界，传播开始时差、资源互斥和先后关系，再临时添加约束，若矛盾则反驳该假设（shaving） | §4.1 给四种局部算法各运行一遍的合计上界 O(m²n⁴)，m 为资源数、n 为活动数。重复传播、试探和线性规划另计。§6 在 ProGen 上评价预处理与松弛求界 | 已有工作会联合利用上界、资源与先后传播。将传输分解为有先后的活动，固定旧预约，再传播窗口，是合理强对照。该文不直接给出保持某个列表调度器浮点轨迹的证明 |

## 两个可检查的迁移结论

1. **端点与固定占用。** 对有正需求的超载子窗，把左端右移至所含跳的最小释放、右端左移至最大截止，整跳需求不会减少，可用容量也不会增加。这给出直接在原坐标上缩窗的论证，不要求按可用容量做除法。若正时长跳没有合法时域，先单独处理。使用浮点数时只能对已经向外放宽的时域应用该推理。与 [W1、W4](windows.md) 对比，可分辨端点枚举与快速实现是否检查同一条件。
2. **经过上一级才有机会省时。** 设 100 个候选里 90 个已被便宜检查排除，昂贵检查也会抓住这 90 个，但对余下 10 个全放行。其独立判败率是 90%，实际到达后的判败率却是 0/10。若连到达都没有，条件概率未定义，须按缺样规则回退。X3 支持按前缀分母统计，但预测启用后的实际时间收益还要比较省下的后续工作，详见[自适应对照](adaptive.md)。

## 检索记录

2026-12-30，通过学术网页索引追到可读论文，按题名、作者和出版信息合并重复版本。以下为复查入口，X1～X4 均查阅了定位的正文。课程讲义、专利、论文集目录和自动生成的综述未计数。与选窗、传播或分级选择没有可检验对应关系的能耗与数据库工作未纳入。

| 目标 | 使用的检索式或连续关键词 | 筛选依据 |
|---|---|---|
| X1 | `"processor demand criterion" jobs demand interval aperiodic set of jobs EDF deadline feasibility theorem finite jobs release pdf` | 核对抢占假设与区间需求的原始归属，未把引理引用的先行工作另计一篇 |
| X2 | `"A Scheduling Model for Reduced CPU Energy" Yao Demers Shenker pdf critical interval intensity EDF algorithm FOCS 1995` | 保留原始会议文，限于完整落窗定义与端点结论 |
| X3 | `"The pipelined set cover problem" pipelined filters cost order adaptive approximation conditional tests PDF ordering greedy algorithms` | 追查 A-Greedy 原文的条件概率、处理时间与监测开销 |
| X4 | `"shaving" "upper bound" constraint programming job shop scheduling bounds propagate test feasibility temporal resource infeasible algorithm original pdf` | 选择同时说明先后约束、临时假设与资源传播的期刊文。未重复计入同一工作的其他稿本 |
