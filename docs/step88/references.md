# Step 8.8 引文核查与主张边界

[英文书目](references.json)按下表顺序排列。前八项沿用 [Step 8.1 的 28 篇文献对照](../step81/README.md)中的键名，另列工作流框架、实例来源和重采样原理。页码以正式印刷页为准，标有 PDF 的位置从所链接文稿的第一页起算。作者稿与正式出版物可能分页不同。

## 调度模型的来源

| 键 | 可核对的位置 | 可支持的论述 | 需要本项目独立论证的部分 |
|---|---|---|---|
| D1 | Topcuoglu 等，[IEEE 记录](https://ieeexplore.ieee.org/document/993206/)和[原文 p.264，§4.2 图 2 第 1–8 行](https://disco.ethz.ch/courses/fs14/seminar/paper/Jochen/4.pdf#page=5) | HEFT 以平均代价计算向上秩，按秩降序选任务，逐处理器插空求最早完成时间 EFT。 | 本文固定同秩顺序、处理器并列规则并增加逐跳日历。等价参照是这些规则下的 Full，原始 HEFT 没有给出这项保证。 |
| D3 | Sinnen 与 Sousa，[出版页摘要、§3 和 §4 开头](https://www.sciencedirect.com/science/article/abs/pii/S0167819103001716)（pp.81–101，[DOI](https://doi.org/10.1016/j.parco.2003.09.002)） | 异构计算节点和链路上的列表调度已有将 DAG 边排到链路上的方法。论文比较了八种节点优先级。 | 本次只核到出版页摘要及章节片段。临时预约的撤销依据 D4。本文未将 D3 的优先级、插空规则或计时视作已经复现。 |
| D4 | Sinnen 等，[出版记录](https://www.sciencedirect.com/science/article/pii/S0743731510002029)、[p.81 的 Tentative scheduling](https://www2.ic.uff.br/~boeres/slides_AP/papers2012/ContentionAwareSchedSinnen2011.pdf#page=5)和 [p.82 的实验对照](https://www2.ic.uff.br/~boeres/slides_AP/papers2012/ContentionAwareSchedSinnen2011.pdf#page=6) | 为计算各处理器的数据就绪时间，先把输入边排到路径上，再在考察下一处理器前撤销。文中的 CA-LS 关闭了主算法 CA-D 的任务复制。 | 候选隔离有明确先例。本项目限定每个任务只放一次，并单独证明跳过试排后仍能保留赢家的日历。 |

## 过载、传播与启用检查

| 键 | 可核对的位置 | 可支持的论述 | 适用范围 |
|---|---|---|---|
| W1 | Vilím，[Springer 出版页](https://link.springer.com/chapter/10.1007/978-3-540-24664-0_23)、[作者稿 PDF pp.2–4，§§2–3](https://vilim.eu/petr/nlogn.pdf#page=2) | 在单一互斥资源上，按最晚完成时刻扫描，用 Θ 树维护活动子集的最早完成界。检测过载的时间复杂度为 O(n log n)。 | 这已能识别单一包络遗漏的子集过载。该复杂度只覆盖已给出活动界后的检查，不能代替准备输入、处理浮点数及核实见证窗的总开销。 |
| W4 | Vilím，[Springer 出版页](https://link.springer.com/chapter/10.1007/978-3-642-21311-3_22)、[作者稿 PDF pp.4–5，§§2.1–2.2、算法 1 第 6–7 行](https://vilim.eu/petr/cpaior2011.pdf#page=5) | 时间表记录区间内必占容量，再与活动的剩余需求合计。区间容量严格不足时可判矛盾。 | 已提交的链路预约可视为固定占用。本文只累计整个可行区间落入检查窗的传输跳，未复制原文的全部传播规则。 |
| A1 | Tolpin 等，[IJCAI 论文 p.676，§4 表 2、式 (1)–(2)](https://ijcai.org/proceedings/2013/0106.pdf#page=3) | Rational Lazy A* 比较计算和绕过第二个启发式的期望后悔值，考虑计算时间与后续展开代价。 | 该分析针对搜索节点。本文需另计特征提取、判定、窗口准备与省下的候选试排。两者保证的对象不同。 |
| A2 | Van Cauwelaert 等，[作者列出的 CP 2014 Doctoral Program](https://pschaus.github.io/publications.html)、[文稿首页脚注及 PDF pp.3–5，§§3.1–3.4、§4](https://arxiv.org/pdf/2607.16523#page=3)、[存档日期](https://arxiv.org/abs/2607.16523) | SEER 在时间表传播达到不动点后预测能量推理能否进一步缩小变量域，并考察分类效果。 | 署名年份按博士生论坛的 2014 年，2026 年为存档年份。原文的分类效果不能推算本项目净耗时。本文的启用表只能选择是否检查，单靠预测不得删除候选。 |
| X4 | Demassey 等，[期刊原文 pp.54–55，§§3–4，尤其 §4.2](https://sofdem.github.io/art/demassey05ijc.pdf#page=4)及 [DOI](https://doi.org/10.1287/ijoc.1030.0043) | 在项目工期上界下做资源与先后约束传播。临时加入约束后若推出矛盾，可反驳该约束。 | 本文的上界来自当前任务已有的完整试排。要反驳的是某个候选还能打平或胜出，不能据此声称整图工期最优。 |

**打平时为什么必须保留。** [W1 作者稿 §3](https://vilim.eu/petr/nlogn.pdf#page=4) 的公式是 `lct(Ω) − est(Ω) < p(Ω)`，随后正文也用 `ECT > lct`。该页可检索文本中的伪代码却显示为 `≥`。这里依据正文数学条件、W4 的严格余量检验和[本项目边界算例](../step81/windows.md)核对。以无旧占用的区间 [7,10) 为例，两个跳的服务时间共 3 秒可以恰好排满，共 4 秒才构成过载。保留打平只说明当前证据不足，仍须遵循完整试排或后续安全检查。

**贡献边界。** [补充证明](proof_notes.md)把 Full 的规划前缀、可保留的打平条件和日历上的严格证据串联起来。[多窗开发对照](../step84_results.md)及[独立留出结果](../step87_results.md)分别回答能否多判败和是否省时。W1、W4 已覆盖子集过载和固定占用的基本思路，A1、A2 已研究有条件地调用昂贵检查。不能用本项目的反例主张这些原理或自适应启用本身为首创。

## 实例出处与统计方法

| 键 | 可核对的位置 | 采用的内容 | 版本和统计边界 |
|---|---|---|---|
| WF | Coleman 等，[正式出版记录](https://www.sciencedirect.com/science/article/abs/pii/S0167739X21003897)与[作者稿 PDF pp.2–4，图 2、§3.1](https://rafaelsilva.com/files/publications/coleman2021fgcs.pdf#page=3) | WfCommons 框架区分执行实例集合 WfInstances、配方、合成工作流生成和模拟。 | 正式卷期为 2022 年，DOI 中含有 2021。本文直接转换所选执行记录。未使用生成器，也未复现实机执行耗时。 |
| DATA | [指定提交的引用和许可说明](https://github.com/wfcommons/WfInstances/blob/9a553f86520289f865b9d35fc64d497a414524c6/README.md#citing)、[DataCite 登记](https://api.datacite.org/dois/10.5281/zenodo.12510982)及 [Zenodo DOI](https://doi.org/10.5281/zenodo.12510982) | 上游要求同时引用仓库 DOI 和框架论文。DataCite 登记作者 Rafael Ferreira da Silva，年份 2024，题名含 v1.5，资源类型为 Software。 | 仓库署名用该 DOI。实际输入使用下文的固定提交、文件路径与摘要，源记录格式为 WfFormat 1.6。两个版本号的含义不同。 |
| BOOT | Efron，[原文 p.3，§2 式 (2.4)–(2.5)](https://blogs.helsinki.fi/bk-club/files/2012/05/Efron_Bootstrap_AS1979.pdf#page=4)及 [DOI](https://doi.org/10.1214/aos/1176344552) | 从经验分布有放回重采样，在重抽样本上重新计算统计量。 | [冻结统计协议](../step87_statistics.md)另行规定按基础图整组配对、分位数插值及多重比较调整。该论文不能保证只有三、四个来源时区间覆盖率准确。 |

**定位同一批输入。** 使用 WfInstances 提交 [9a553f86520289f865b9d35fc64d497a414524c6](https://github.com/wfcommons/WfInstances/commit/9a553f86520289f865b9d35fc64d497a414524c6) 中的四条 Montage、三条 Seismic Cross Correlation 执行记录。逐文件链接、转换和缺失值见[源记录清单](../step87_sources.md)，原始 JSON、作者字段及许可证见[本地归档](../../examples/step87/public/upstream/)。这些记录来自同一批应用族。重采样时，每一源记录的网络与带宽变体随该记录一起抽取，计时轮数不增加独立样本量。
