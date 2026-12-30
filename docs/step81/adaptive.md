# Step 8.1 自适应安全剪枝的近邻方法

[返回 Step 8.1](README.md) · [容量判据](windows.md) · [跨领域对照](transfer.md)

**结论。** [Step 8.5](../algorithm_plan.md#step-85-自适应安全剪枝)中的三件事均有先例。A1、A6 已按预期节省时间决定是否追加计算，A2 已预测廉价传播之后是否值得再做昂贵的容量推理，A3 已用资源压力限制昂贵检查的范围。A4 连“固定搜索前缀、分别计量有用和无用调用”也有对应方法。投稿时应把问题收窄到**在原 Full 的决策不变时，加入一层检查能否比已有简单规则进一步减少调度时间**。本文只做原文核对和手算推导，未运行新实验。

## 检索与筛选

2026-12-30 通过公开网页检索会议论文集、出版社、大学和作者存档。先从启发式选择和约束传播两条线检索，再沿 A2 的相关工作追到 A3，按作者检索到 A4。下列为实际检索式，书目表给出核查位置。没有用搜索排名或引用量判断质量。

| 检索式 | 纳入理由 |
|---|---|
| `Rational Lazy A* value of information selective heuristics computation cost expensive heuristic bypass pdf` 与 `"Rational deployment of CSP heuristics" pdf` | A1、A6 直接给出额外计算的时间价值判据 |
| `"energetic reasoning" scheduling "adaptive" trigger only when cost filtering algorithms scheduling propagator activation expensive` 与 `"SEER: Supervised Learning to Control Energetic Reasoning" author PDF arxiv` | A2 在同一调度约束上串联廉价和昂贵传播 |
| `"An Approximative Criterion for the Potential of Energetic Reasoning" filetype:pdf Berthold` 与 `"An Approximative Criterion" Energetic Reasoning "Theorem" algorithm O(n) potential pdf interval scheduling Berthold 2011 theorem density formula` | A3 区分有证明的必要条件和经验阈值 |
| `"Understanding the Potential of Propagators" PDF performance scheduling expensive potential runtime` | A4 评估跳过无效激活的潜在收益 |
| `Domshlak Online Speedup Learning for Optimal Planning selective max heuristic pdf author` | A5 多下界选择及预测开销 |
| `"A theoretical framework for constraint propagator triggering" pdf` 与 `"dynamic" "propagators" machine learning deciding whether to propagate expensive filtering algorithms benefit propagator selection time cost constraint programming` | A7、A8 对照有证明的免调用与基于历史的经验切换 |

同一工作只计一次。A2 的博士生论坛版本与后来上传的预印本合并，A3 的技术报告和会议论文合并。A5 选期刊版，排除更早的 [AAAI 版](https://ojs.aaai.org/index.php/AAAI/article/download/7741/7601)。[后续 A* 与 IDA* 综合研究](https://www.sciencedirect.com/science/article/pii/S0004370217301261)与 A1 的核心判据重合，不另计。[混合整数规划割平面选择](https://proceedings.mlr.press/v162/paulus22a.html)主要研究改变松弛的选择，距离保留固定试排决策更远。未做付费数据库穷尽检索。以下“最近”仅指此次查到且核对过的工作。

## 原文对照表

下表的页节均针对所链接的正文。A3 对照了会议摘要及技术报告正文转录，未拿到会议版全文。其余条目核对了正文中的所列位置。计时均指原论文的测量对象，不能据此跨系统排名。ER 指 energetic reasoning，即按时间区间比较资源需求与可用容量。

| 编号 | 作者、题名、出处与核查位置 | 模型、判据与保证 | 复杂度和计时范围 | 与 HCDS 的差别 |
|---|---|---|---|---|
| A1 | David Tolpin、Tal Beja、Solomon Eyal Shimony、Ariel Felner、Erez Karpas，[Towards Rational Deployment of Multiple Heuristics in A*](https://ijcai.org/proceedings/2013/0106.pdf)，IJCAI 2013。正文 §4 表 2、式 (1)–(2)，表 4 | 可采纳启发式的 A* 搜索。节点到达 OPEN 队首后，RLA* 比较调用和跳过昂贵估值的期望后悔值。近视模型允许改变搜索展开过程 | 给定参数时式 (2) 为常数次算术，未核实含估参的统一复杂度。表 4 报规划求解数、共同解出实例的规划时间几何均值等 | 解的最优性与按 Full 逐项等价是不同保证。子树展开和重新入队的成本不能直接代入试排 |
| A2 | Sascha Van Cauwelaert、Michele Lombardi、Pierre Schaus，[SEER: Supervised Learning to Control Energetic Reasoning](https://arxiv.org/pdf/2607.16523)，[CP 2014 Doctoral Program](https://pschaus.github.io/publications.html)。正文首页脚注、§§3.1–3.4、§4。[2026 为存档日期](https://arxiv.org/abs/2607.16523)，按博士生论坛工作列入 | 不可抢占活动的累积资源约束。时间表传播 TT 达到不动点后，预测再跑一次 ER 是否还能删值。预测只控制启动，漏启可失去额外传播 | 本文所用 TT 和 ER 分别按 O(n²)、O(n³) 讨论，§3.3 的特征还有单独成本。§3.4、§4 评估误启率、召回率等，未证明端到端加速 | 最接近“先廉价，后判断是否做昂贵容量检查”。删值标签不含绕过后续试排能省多少时间 |
| A3 | Timo Berthold、Stefan Heinz、Jens Schulz，[An Approximative Criterion for the Potential of Energetic Reasoning](https://link.springer.com/chapter/10.1007/978-3-642-19754-3_23)，TAPAS 2011，229–239。会议摘要两段及 [ZIB 11-12 正文转录](https://www.academia.edu/28998695/An_Approximative_Criterion_for_the_Potential_of_Energetic_Reasoning) §3.1 定理 2、算法 1、推论 3、§4。[作者版本对应关系](https://www.zib.de/members/heinz) | 资源受限项目调度。由活动可行时间跨度上的均摊需求构造直方图，寻找高压力时段，再执行 ER。检测不可行的必要条件和参数化选段的覆盖范围有区别 | 报告中直方图 O(n log n) 时间、O(n) 空间，算法 1 仍可达 O(n³)。§4 在 PSPLIB J30、J60 上统计 SCIP 求解时间及搜索节点，单例限一小时 | 已有不依赖学习的强对照。搜索节点可变。不能沿用其经验阈值作禁止试排的证据 |
| A4 | Sascha Van Cauwelaert、Michele Lombardi、Pierre Schaus，[Understanding the Potential of Propagators](https://link.springer.com/chapter/10.1007/978-3-319-18008-3_29)，CPAIOR 2015，427–436。[正文](https://research.dial.uclouvain.be/server/api/core/bitstreams/baf21f4c-8910-4d65-b9c1-b0af7b717a6a/content) §2、§3 的 Energetic Reasoning 实验 | 记录基准分支并按相同次序重访共有节点，允许更强传播跳过子树。分开记录产生和未产生删值的耗时，估算理想触发器的潜力 | 以 O(n²) 时间表和 ER 检查为基础，考察附加 O(n³) 传播降为 O(n²) 等假想配置。报告相对基准的求解时间分布，含估算 | 控制共同前缀已有先例。理想触发上限不能充当实际策略的实测收益，HCDS 还须核对每步获选日历 |
| A5 | Carmel Domshlak、Erez Karpas、Shaul Markovitch，[Online Speedup Learning for Optimal Planning](https://arxiv.org/pdf/1401.5861)，JAIR 44，2012，709–755。正文 §§4–5、§6 表 6 | 最优规划中的 Selective Max。用成本比与搜索树模型制定标签，高置信度时只算选中的启发式，否则求最大值并更新分类器。估值仍取自可采纳启发式 | 多启发式扩展对每对做一次分类，h 个有 h(h−1)/2 对，单次成本依模型。表 6 报学习和分类占总时间比例 | 可借鉴不确定时多算和特征计费。项目需在留出前冻结规则，执行期间不从留出标签更新 |
| A6 | David Tolpin、Solomon Eyal Shimony，[Rational Deployment of CSP Heuristics](https://www.ijcai.org/Proceedings/11/Papers/120.pdf)，IJCAI 2011，680–685。正文式 (8)、算法 1、表 1–2 | 回溯求解 CSP 时，估计解的数目来决定取值顺序，期望搜索时间节省大于估值开销才继续获取信息。依赖近似分布与子问题假设 | 式 (8) 比较为常数次算术，估计解数及整体复杂度未核实。表 1 含广义数独求解秒数与相对时间，表 2 比较随机部署 | 净信息价值已有先例。这里改变取值顺序，HCDS 只决定是否做额外检查 |
| A7 | David A. Cohen、Christopher Jefferson、Karen E. J. Petrie，[A Theoretical Framework for Constraint Propagator Triggering](https://heather.cafe/publications/papers/cohen2016triggering.pdf)，SoCS 2016，19–27。正文定理 1、2、7 和结论 | 约束传播器的支持集。状态缩小但仍保留支持集时，再传播仍无删值。讨论动态支持与静态支持的区别 | 理论分析支持集大小，静态支持可能覆盖几乎全部文字。未核实统一维护复杂度，无可用于本项目的配对计时 | 证明一次调用必定无效，比允许漏掉可用证据更强。HCDS 漏启后依靠剩余安全检查或完整试排保持结果 |
| A8 | Anastasia Paparrizou、Kostas Stergiou，[Evaluating Simple Fully Automated Heuristics for Adaptive Constraint Propagation](https://www.lirmm.fr/~paparrizou/papers/ictai12.pdf)，IEEE ICTAI 2012。正文 §III、§IV.A 表 I | 约束满足问题中，上次修订删值或使域清空时启用强传播，比较 GAC 与 maxRPWC、SAC 等。不同配置可探索不同数量节点 | 触发依赖前次事件，未核实各传播器加监控的统一复杂度。表 I 比较平均 CPU 时间、节点数及强传播占比，单例 CPU 限六小时 | 说明简单规则也应对照。项目不得根据当前实测耗时、未来重放或留出标签选分支 |

## 最近方法能推到哪一步

### 预期收益已有公式

A1 表 2 的 `t_d` 包括额外估值及重新入队，`t_e` 包括展开与对子节点做廉价估值，`b` 是局部分支数，`p_h` 是昂贵估值有助于避免展开的概率。按其近视假设，式 (1) 可直接移项。

`(1 − p_h)t_d < p_h[t_e + (b − 1)t_d]  ⇔  p_h(t_e + b t_d) − t_d > 0`

这足以排除将“概率乘节省量再减成本”本身当作创新。A2 §3.1 已用约束状态预测有无进一步删值，也明确把传播时间放在后续讨论。A4 则提示即便某次传播有用，净时间也可能不利。三者都没有给出本项目特定链路日历下后续试排的实际节省。

对同一前缀、当时最优完成时间 U 和已到达第 k 级的候选，令 Y 表示该级能给出严格判败证据，R 表示跳过该级后原本还要付出的剩余时间。若未判败时后续成本不变，则毛节省的条件期望为

`E[1{Y} R | 到达 k, z] = P(Y | 到达 k, z) × E[R | Y, 到达 k, z]`。

后一项须按能判败的候选计，不能乘所有候选的平均试排成本。后面若本有一次很便宜的排除，R 就很小。若失败的检查也会预热缓存或复用临时结果，两条后续路径可能成本不同。开发集应记录同前缀开关后的剩余时间差，核对近似偏差。两条路径共同支付的特征提取和决策开销在局部差分中可能抵消，仍须在相对固定策略的总调度时间 T 中完整计入。

### 压力筛选不能取代过载证明

A3 §3.1 将活动的总需求均摊在最早开工至最晚结束之间。其定理 2 对文中离散时间 ER 需求给出近似关系。由过载推出窗内存在高密度时刻，与算法 1 用参数筛选连续高密度区间是两个条件。不能据前者断言任意阈值、任意选段都保留全部过载证据。技术报告镜像的公式排版有损，本文不据此移植系数。

对本项目的整跳包含规则，若将服务量均摊到各自可行时域，再叠加旧预约，峰值不超过单位容量时可以跳过该项检查。[积分推导、适用条件与有限域复核](checks.md)给出了理由。此时仍可能没有连续可用空隙。

对[两张手算小图](../algorithm_plan.md#step-84-多时间窗容量剪枝)，末段 `[7,10)` 的密度分别为 `1/9 + 2/3 + 2/3 = 13/9` 和 `1/9 + 2/3 + 1/3 = 10/9`。两者都超过 1，只能说明还得检查。完整落窗需求分别为 4 和 3，可用容量均为 3。严格比较只能排除首例，次例可追平 U，必须保留。A1、A2、A5、A6、A8 的选择规则单独都无法完成这一判定。A3 的 ER 若覆盖该窗且按同一资源模型建模，可发现首例的过载。不能由此推断其参数化实现必选该窗，更不能推断打平时会选与 Full 相同的处理器。

若每次都重建密度曲线，可能比直接扫描共同截止的后缀窗更慢。应单独计入提取预约、排序和维护曲线的成本。

## 给后续实验的可证伪建议

1. 沿用[实验计划](../experiment_plan.md#step-8-实验与验收)中的固定与自适应、单窗与多窗消融。在同一候选顺序、判据及选窗预算下，增加按压力启用、仅预测有无新增判败、预测净时间收益三个对照。前两项分别借鉴 A3 和 A2，标为 HCDS 模型适配。预测组共用特征与开发样本，冻结前同时选定阈值。
2. 区分证据覆盖和收益。逐级报告到达数、真实可排除数、误启和漏启，分母分别列明。用开发集同前缀的配对开关记录核查漏掉的节省和白做的检查。诊断计时与正式 T 分开。理想选择仅作离线参照，不把事后结果交给调度器。
3. 任意选择错误只能增加工作或漏掉剪枝机会。要求强制全开、全关、刻意反向触发时，均与原 Full 逐步核对胜者、时间、槽序、链路预约及独立重放。只接受有严格证据的排除。若净收益策略只胜全开、未胜开发集预选的固定版或简单压力触发，则保留等价性结果，收窄加速主张。
