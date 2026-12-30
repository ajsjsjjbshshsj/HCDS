# Step 8.1 · 窗口容量、过载检验与非抢占推理

[返回 Step 8.1](README.md) · [自适应启用](adaptive.md) · [多跳例与有限域复核](checks.md)

**查新判断。** [Step 8.4](../algorithm_plan.md#step-84-多时间窗容量剪枝) 的两个算例均在经典一元资源过载检验的能力范围内。W1 已给出任意子集的快速检验，W4 已处理窗口内固定占用与剩余需求。研究重点应放在如何从原 Full 的当前前缀构造安全界、哪些检查值得做，以及在浮点日历上如何保留每一次决策。下面的推导和手算是本项目的分析，均未计入已实现结果。

## 检索与筛选

2026-12-30 通过网页检索、原文参考文献追溯和题名复查，访问作者主页、TU/e 机构库、AAAI 及 ScienceDirect。以[算法计划的检索起点](../algorithm_plan.md#step-81-方法边界与-step-82-等价参照)为线索。下列为实际查询，按问题归组。

| 查找对象 | 检索式 | 纳入依据 |
|---|---|---|
| W1、W2 | `Vilim unary resource overload checking Theta-tree O n log n paper pdf edge finding non preemptive algorithm`，`"Linear-Time Filtering Algorithms for the Disjunctive Constraint" overload check Fahimi Quimper` | 直接判断单链路的全包含子集，核对严格不等式与排序成本 |
| W3、W4 | `energetic reasoning overload checking release deadlines fixed interval cumulative scheduling task subset Baptiste Le Pape Nuijten intervals paper PDF`，`Vilim time table edge finding timetable edge finding cumulative paper PDF fixed tasks resource scheduling` | 区分可中断松弛、不可中断的必需占用及已固定预约 |
| W5、W6 | `alternative scheduling cumulative energetic reasoning revisited O(n²) Derrien Petit practical algorithms paper pdf`，`"Filtering Algorithm for the Energetic Reasoning" Ouellet Quimper 2018 LNCS DOI Springer CPAIOR` | 核对减少检查区间与隐式求极值的先例 |
| W7、W8 | `Carlier more powerful energetic reasoning cumulative scheduling 2026 time windows energy intervals propagation checker`，`Carlier Sahli Jouglet Pinson 2022 O(n α(n) log n) energetic reasoning checker cumulative scheduling revised algorithm intervals Elsevier` | 核对近期更强的能量下界和使用资源占用曲线的检查 |

定向筛选涵盖能直接改变判败条件、检查范围或可比开销的工作，不代表穷尽检索。按工作去重，W2 的作者稿与会议版只计一次。[Derrien 与 Petit 的早期稿](https://arxiv.org/abs/1310.5564)侧重检查区间，本表选能同时核对判败和传播的 W5。[Carlier 等的快速检查器](https://doi.org/10.1080/00207543.2021.1923853)是后续补查线索，本次优先保留能逐节核实的 W6 和增强判断能力的 W7，未将该线索计入八篇。若声称优于现有最快能量检验，应先补核该文及此后改进。

## 文献对照

下表按原文的资源模型报告。n 指该资源上的任务数。检查器尝试证明无解，传播器还会收紧变量的允许取值。下文的“完整”只针对指定过载规则。所有原文计时与 HCDS 的宿主机调度耗时 T 分开。

| 编号与原文 | 核查层级与位置 | 模型、判据和保证 | 复杂度与原文计时 | 对 HCDS 的含义 |
|---|---|---|---|---|
| W1 · Petr Vilím，2004，CPAIOR，[O(n log n) Filtering Algorithms for Unary Resource Constraint](https://vilim.eu/petr/nlogn.pdf) | 正文 §1–3、§7 表 1 | 单资源、不可中断。Θ-tree 维护子集最早完工量，按最晚完成时刻扫描，精确找出是否存在过载子集 | 过载检查 O(n log n)。表 1 只计 shaving 下界验证的 CPU 秒数，含多项传播 | 最近的判据。映射到空闲时轴后可直接比较。论文未给出本项目的浮点扩界 |
| W2 · Hamed Fahimi、Claude-Guy Quimper，2014，AAAI，[Linear-Time Filtering Algorithms for the Disjunctive Constraint](https://cquimper.github.io/publications/overloadcheck.pdf) | 正文式 (2)、Preliminaries、定理 2、Overload check、表 1–3 | 互斥活动，time line 结构仅需插入和读取最早完工量。与 W1 采用相同严格过载规则 | 假设固定位宽整数可线性排序，摊还总计 O(n)。随机例给毫秒与回溯数，作业车间和开放车间比较限时回溯数，作者对过载项的提速未下确定结论 | 不能将线性排序前提直接用于浮点时刻，也不能由渐近阶推定调度加速 |
| W3 · Philippe Baptiste、Claude Le Pape、Wim Nuijten，1999，Annals of Operations Research 92，[Satisfiability tests and time-bound adjustments for cumulative scheduling problems](https://pure.tue.nl/ws/files/2932572/Metis219020.pdf) | 正文 §2.2–2.3，命题 6、图 4、§2.3.2、图 6、§4 | 累积资源，从可中断松弛到不可中断的左右极端放置。用窗内最少能量给出必要条件，可计部分重叠 | 左右移检验 O(n²)，相应调界 O(n³)。§4 比较搜索回溯数和 CPU 秒数 | 给出了比整跳包含更强的判断。扩展到这项规则时须重新论证选窗覆盖 |
| W4 · Petr Vilím，2011，CPAIOR，[Timetable Edge Finding Filtering Algorithm for Discrete Cumulative Resources](https://vilim.eu/petr/cpaior2011.pdf) | 正文 §2.1–2.2 算法 1、算法 2 后的 Time Complexity、§5 表 2 | 离散累积资源。必占部分进入时间表，余量可拆分，按任务区间检验剩余容量是否为负，另可推断边界 | 算法 1 和算法 2 单次均 O(n²)，达到不动点可能需多轮。PSPLIB 下界搜索按改进步骤限时 | 最接近扣除固定预约的公式。将旧预约作为固定活动后，时间表还能容纳待排跳的必占段 |
| W5 · Alban Derrien、Thierry Petit，2014，CP，[A New Characterization of Relevant Intervals for Energetic Reasoning](https://albanderrien.fr/files/2014_CP_AlbanDERRIEN_Characterization.pdf) | 正文命题 1、定理 1–2、§5.1–5.3 表 1–2 | 整数累积模型，分别刻画保留能量检验和完整调界所需的区间集合 | §5.1 缩小二次检查器的区间集合。Choco 配合时间表，以每搜索节点微秒计时 | 有证明地缩减区间已有先例。按预算截断可能漏报，需回退 Full |
| W6 · Yanick Ouellet、Claude-Guy Quimper，2018，CPAIOR，[A O(n log² n) Checker and O(n² log n) Filtering Algorithm for the Energetic Reasoning](https://cquimper.github.io/publications/energetic.pdf) | 正文 §2、§5–8，图 2、表 1 | 整数累积模型，用 Monge 性质与区间查询隐式检索负余量，分别处理判败与调界 | 检查 O(n log² n)，调界在文中假设下平均 O(n² log n)，最坏上界 O(n² log² n)。比较 BL、PSPLIB 优化求解时间，限时 20 分钟 | 若主张高效检查，需和利用结构的检验比较，朴素逐窗扫描只适合作小图核对 |
| W7 · Jacques Carlier、Antoine Jouglet、Kristina Kumbria、Abderrahim Sahli，2026，Discrete Applied Mathematics 378，[More powerful energetic reasoning for the cumulative scheduling problem](https://www.sciencedirect.com/science/article/pii/S0166218X25004068) | 出版正文 §1、§2.2、§4 命题 5、§6.2.1、§8 图 9–10 | 整数不可中断任务，利用窗口两侧的可用资源，通过三分配问题上界限制能移到窗外的量，从而强化窗内需求 | 容量 m 下最坏 O(n³m²)。区分提前判败和扫完全部区间的检查 CPU 时间，另列求解器结果 | 强界存在额外开销。HCDS 单链路容量为 1，不能照搬离散相邻时刻或预设增益 |
| W8 · Roger Kameugne、Rosaly Zoller Bodo Ngono、Yves Pascal Ndjopnang Wantiep，2026，European Journal of Operational Research 335(2)，[Improved energetic reasoning checker for cumulative constraint with profile](https://www.sciencedirect.com/science/article/abs/pii/S0377221726002833) | 出版页摘要第 1–3 段、§7 公开摘录，未核全文证明 | 累积资源，Profile 结构。作者称新检查包含经典能量检验的判败能力，只显式访问线性数量的有用区间 | 摘要报告由 O(n² log n) 降至 O(n²)，CuSP 与 RCPSP，涉及 CP 求解器。单次检查计时边界未核实 | 不能只凭“显式窗口少”主张创新。对浮点旧预约和本项目保序的适用性待核实 |

W8 另核了[同题早期稿](https://satcpdp25.github.io/submissions/satcpdp-25_paper_3.pdf)第 5 节定理 10 与第 6 节。早期稿作者顺序不同，结论把低复杂度算法列为后续工作。表内二次复杂度只引期刊摘要，不回填给早期稿，两版合计一项。

**严格性复核。** W1 §3 正文的过载条件为 `lct(Ω) − est(Ω) < p(Ω)`，随后文字也采用严格大于。可检索 PDF 的伪码文本有一处显示为 `≥`，本文按正文数学条件、[W2 式 (2) 的会议版](https://ojs.aaai.org/index.php/AAAI/article/download/9125/8984)和下方打平例交叉校验。容量恰够时没有严格判败证据。

## 等价范围与强对照

以下仅对一条有向链路、固定已提交日历、**精确实数算术**推导。给定某个候选和已完整试排的上界 U，假设候选能做到 EFT ≤ U。由前驱与路径前缀给出最早释放下界 r，由最迟计算起点与路径后缀给出最晚结束上界 d。对每个待排跳 j，设 `0 ≤ rⱼ < dⱼ`，服务占用下界 `pⱼ > 0`。无效或不确定的界按[项目数值保护](../algorithm_plan.md#逐级等价性与数值保护)处理。旧预约互不重叠，不能把同一跳既作占用又作待排需求。

令 F(t) 为 [0,t) 内空闲时长，故 F 单调不减，在旧预约内为常数。设 W = [a,b)，只计 `rⱼ ≥ a 且 dⱼ ≤ b` 的跳。全包含窗族的过载条件为

```text
存在 a < b，使 Σ_{rⱼ ≥ a, dⱼ ≤ b} pⱼ > F(b) − F(a)。
```

把每跳换成 `(F(rⱼ), F(dⱼ), pⱼ)` 后，**存在上述窗口，当且仅当存在 W1 的过载子集**。

1. 若 W 过载，取其中全部满足包含条件的跳为非空集合 Ω。由单调性，`max_Ω F(dⱼ) − min_Ω F(rⱼ) ≤ F(b) − F(a)`，故 Ω 过载。
2. 若变换后 Ω 过载，回到原轴取 `a = min_Ω rⱼ`、`b = max_Ω dⱼ`。两端的 F 值恰为变换后对应极值。窗内需求至少为 Ω 的需求，因此原窗过载。无需对 F 求逆，整窗被旧预约覆盖、变换后两端重合也成立。

这同时证明释放与截止端点配对足以覆盖**整跳包含**规则。对实际 EFT 的推论另有前提。若假设能追平 U，则每个被计跳都得在窗内完成，并且只能使用扣除旧预约后的容量。过载与假设矛盾，故 EFT 严格大于 U。这个论证不保证检查通过就有连续空档，也未给出跨链路可行计划。W4 §2.2 从另一方向解释了同一扣减，取单位容量，把旧预约作为完全固定的活动，只把这些活动记入时间表，待排活动保留完整需求，即得到上述余量公式。原文还进一步处理待排活动的必占部分。

| 比较对象 | 能覆盖的范围 | 对单链路 q 个待排跳的代价 |
|---|---|---|
| 单包络、用计算槽直接收紧一次 | 每次仅一个窗，可能遗漏局部过载 | 汇总 O(q)，另算日历访问 |
| 共同截止释放后缀 | 共同截止时只需按释放降序扫描，同刻一起处理，此时覆盖全部包含窗 | 排序与扫描 O(q log(q+1)) |
| 不同截止的端点全枚举 | 至多 q² 对端点，适合小图独立核对 | 逐窗重扫 O(q³) |
| W1 等价扫描 | 按 F(d) 递增插入，以 F(r) 排叶，树根维护已插入任务中最大的“子集最早释放加需求总量”。某批树根严格超过本批截止即判败 | 已有变换端点时 O(q log(q+1)) 时间、O(q) 辅助空间 |
| 有限预算选窗 | 每个找到的过载证据仍有效，漏报时完整试排。未证明覆盖全部窗口前，不能宣称与完整过载检验等强 | 实测选窗、检查及回退的合计耗时 |

若有 k 个有序旧预约，可用 O(k) 时间与空间准备忙时前缀，按端点二分定位并扣除部分相交，变换代价 O(q log(k+1) + q)。这是一种精确算术下的成本估计。动态提交后的索引维护、缓存和数值保护都须单列并计入 T。比较总收益时双方采用同样的可用索引与输出设置。

## 手算与可证伪边界

以下均为秒，除标明的浮点例外采用精确值。

| 情形 | 逐项判断 | 能区分什么 |
|---|---|---|
| 规划原例，U = 12，计算 2，末跳 (r,p) 为 (1,1)、(7,2)、(7,2) | 截止 10。旧下界 11，整窗 [1,10) 为 5 ≤ 9，后缀 [7,10) 为 4 > 3。末跳到 11，Full 的 EFT = 13 | W1 和共同截止扫描都能排除。只证明相对旧包络有增量 |
| 只把最后一跳改成 (7,1) | 旧下界仍为 11，整窗 4 ≤ 9，后缀 3 = 3。末跳到 10，Full 的 EFT = 12 | 必须继续试排。若候选处理器编号更小，将打平者删除会改变赢家 |
| 不同截止的单链路，(r,d,p) 为 (1,8,1)、(3,6,2)、(3,6,2) | 只取最晚截止 8 时，5 ≤ 7，4 ≤ 5。检查 [3,6) 则 4 > 3 | 一个固定右端会漏报，完整 W1 能判。此为链路子问题，未宣称生成了整图 |
| 碎片例，(1,10,5)，旧预约 [4,6) | 总空闲 7，左右各 3、4。整跳包含窗全部通过。任何连续放置都占用 [5,6)，与预约相交。计算槽空闲、计算 2 时，Full 最早插入 [6,11)，EFT = 13 | W4 的必占时间表能发现冲突。空闲时轴压缩会隐藏碎片 |
| 必占段为空，(1,9,4)，旧预约 [4,6) | 总空闲 6 分为 3 和 3。共同必占段 [5,5) 为空，但最早放在 [1,5)、最晚放在 [5,9) 都至少压入旧预约 1 | 仅比较逐点必占量仍会漏报。W3 按窗口的最少占用可判败 |

最后一例用 W3 §2.3 的左右移规则复核。单个不可中断任务对 [a,b) 的最少占用为 `max(0, min(p, b−a, r+p−a, b−d+p))`。取 [4,6) 得 `min(4,2,1,1) = 1`，可用容量为 0。该推导依赖连续服务，允许中断时可在两侧拆开。要引入此类部分计量，需要重新证明安全界和选窗范围，不能把相交的跳整段算入，也不能叠加不同窗口的缺口。

### 浮点边界

取 binary64 就近舍入、同距取偶，B = 2⁵²，唯一旧预约 [0,0.5)，a = B + 2，b = B + 5。一个从 a 起长 3 的跳可恰好在 b 结束。精确的 F(a)、F(b) 分别为 B + 1.5 和 B + 4.5，分别舍入后为 B + 2 和 B + 4。直接用这两个数相减得到 2，会把能打平的候选错误排除。此例针对未经保护的前缀差，未指认现有实现有误。

因而，若采用变换扫描，首先要保证原时轴释放向早、截止向晚、实际占用向下扩界。再对 F(r) 取下界、F(d) 取上界，树内需求与最早完工量逐次向下扩界，或只用树定位疑似过载集合，再在原轴按已有规则核实需求下界严格超过容量上界。只对最后一次减法向上舍入无法修复此前的精度损失。两种方案均需另证、差分及计时。无法确认时完整试排。

## 对投稿方案的约束

- **Step 8.2～8.4** 保留单窗、直接收紧一次、共同截止后缀、不同截止的完整快速检验，以及小图全枚举。实际输入若全是共同截止，单列该情形，不把 O(q³) 枚举当作唯一强对照。
- **Step 8.5** 先记录完整检验相对于单窗的新增严格排除。若受限选窗可少做检查，但漏掉的判败引起更多试排，应比较包含回退在内的 T。在同候选顺序、同索引条件下与开发集选定的强固定版配对。策略只能决定是否检查。
- **可主张的增量** 取决于能否证明每次跳过相对原 Full 的严格落败，保持处理器、槽序、链路预约和重放逐项一致，并在独立留出上降低总耗时。仅有更多判败、少量窗口或原例通过，均不足以声称创造了新过载判据。
