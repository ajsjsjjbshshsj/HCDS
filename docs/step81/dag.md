# 异构 DAG 的竞争试排与处理器选择

[返回 Step 8.1](README.md) · [窗口检验](windows.md) · [多跳例与有限域复核](checks.md)

**最接近 Full 的是 D3 的竞争感知列表调度，以及 D4 明确写出的逐处理器临时试排。** D4 还给出了保持处理器和任务顺序、重新计入通信竞争的实验对照。D6 直接研究如何降低处理器选择的开销。这些工作把本项目可以主张的内容收窄到一个问题。在确定的 Full 规则下，能否用比试排便宜的判败证据跳过部分工作，同时逐步复现同一计划、链路预约和独立重放？

## 检索与筛选

2026-12-30 通过公开网页检索，回查 IEEE Xplore、ScienceDirect、MDPI 出版页、作者机构记录和大学托管的论文。以[前期对照](../step7/related_work.md)为起点，沿 D4 的参考文献 [25] 和 [27] 回查 D3 和 D5。下表保留实际使用的代表性查询，可按题名、作者、DOI 和定位列复查。未做付费数据库全量导出，搜索排序会变化。

| 检索目的 | 检索式 |
|---|---|
| 原始处理器选择循环 | `"Performance-effective and low-complexity task scheduling for heterogeneous computing" HEFT CPOP academic pdf` |
| 预估代价怎样影响决策 | `site:par.cse.nsysu.edu.tw "List Scheduling Algorithm for Heterogeneous Systems by an Optimistic Cost Table" "OEFT" "Fig." OCT` |
| 临排、撤销及其代价 | `"contention-aware" "tentative" scheduling "Sinnen" list scheduling complexity processor evaluation task duplication algorithm` |
| 竞争感知列表调度和拓扑 | `"List scheduling: extension for contention awareness" Sinnen 2004 pdf insertion scheduling processor priorities`、`"Communication contention in task scheduling" Sinnen Sousa link communications "edge scheduling" network routing task 2005 site:researchportal.ulisboa.pt` |
| 保持判据的加速 | `HEFT algorithm "same schedule" reducing complexity faster list scheduling parallel earliest finish time task processing`、`"Low-Cost Task Scheduling for Distributed-Memory Machines" "processor selection" "earliest" radulescu theorem proof 648 filetype:pdf LSSP` |
| 早停与下界 | `"CA-LS" "heuristic" pruning early abort "processor selection" algorithm complexity evaluation lower bound link scheduling tentative skip "tentative scheduling" network list scheduling graph contention processor` |
| 近年竞争模拟及候选筛选 | `"DAG" "scheduling" "task scheduling" 2025 "communication contention" routing heterogeneous network list scheduling PEFT topology link processors` |

优先纳入能回答下列至少一个问题的原始论文。处理器如何比较？竞争如何进入试排？省掉的计算是否改变赢家？加速测的是生成计划、估计工期还是执行工作流？同篇不同镜像只计一次。综述、演示稿、转述的定理不作主证据。[Sinnen 与 Sousa 的早期插空论文](https://doi.org/10.1007/3-540-44681-8_25)与 D3～D5 的覆盖重叠，留作沿革线索。下文 D6 的技术报告只用于说明一个可核对的选择规则，未并入期刊正文，也不单独计数。

## 八篇论文的证据位置

“正文”表示核对所列原文部分。D1 和 D2 使用公开 PDF 的可检索原文页，D3 只读到出版页展示的章节片段。仅摘要的条目不能据此判定全文没有某项机制。卷期年和 DOI 中的年份可能不同。

| 编号 | 作者、题名与出版信息 | 核查层级与定位 |
|---|---|---|
| D1 | Haluk Topcuoglu、Salim Hariri、Min-You Wu. [Performance-effective and low-complexity task scheduling for heterogeneous computing](https://doi.org/10.1109/71.993206). IEEE Transactions on Parallel and Distributed Systems, 2002, 13(3), 260–274. | 正文 · [§4.2 图 2](https://disco.ethz.ch/courses/fs14/seminar/paper/Jochen/4.pdf#page=5) 第 6～8 行、[§4.3 图 5](https://disco.ethz.ch/courses/fs14/seminar/paper/Jochen/4.pdf#page=7)、[p.268 图 7](https://disco.ethz.ch/courses/fs14/seminar/paper/Jochen/4.pdf#page=9) |
| D2 | Hamid Arabnejad、Jorge G. Barbosa. [List Scheduling Algorithm for Heterogeneous Systems by an Optimistic Cost Table](https://ieeexplore.ieee.org/document/6471969/). IEEE Transactions on Parallel and Distributed Systems, 2014, 25(3), 682–694. [DOI](https://doi.org/10.1109/TPDS.2013.57) | 正文 · [p.687 式 (7)～(9)、算法 1 第 4～9 行](https://par.cse.nsysu.edu.tw/resource/paper/2022/220208/List_Scheduling_Algorithm_for_Heterogeneous_Systems_by_an_Optimistic_Cost_Table.pdf#page=6)，复杂度核对出版摘要 |
| D3 | Oliver Sinnen、Leonel Sousa. [List scheduling: extension for contention awareness and evaluation of node priorities for heterogeneous cluster architectures](https://doi.org/10.1016/j.parco.2003.09.002). Parallel Computing, 2004, 30(1), 81–101. | 正文片段 · [出版页摘要、第 3 节开头及第 4 节开头](https://www.sciencedirect.com/science/article/abs/pii/S0167819103001716)，临排流程另由 D4 p.81 和 p.82 的 CA-LS 对照核实 |
| D4 | Oliver Sinnen、Andrea To、Manpreet Kaur. [Contention-aware scheduling with task duplication](https://doi.org/10.1016/j.jpdc.2010.10.004). Journal of Parallel and Distributed Computing, 2011, 71, 77–86. | 正文 · [§2.2.1 算法 1、§2.3 式 (8)](https://www2.ic.uff.br/~boeres/slides_AP/papers2012/ContentionAwareSchedSinnen2011.pdf#page=2)、[p.81 Tentative scheduling](https://www2.ic.uff.br/~boeres/slides_AP/papers2012/ContentionAwareSchedSinnen2011.pdf#page=5)、[pp.82–83 Complexity、§5～5.2](https://www2.ic.uff.br/~boeres/slides_AP/papers2012/ContentionAwareSchedSinnen2011.pdf#page=6) |
| D5 | Oliver Sinnen、Leonel A. Sousa. [Communication contention in task scheduling](https://doi.org/10.1109/TPDS.2005.64). IEEE Transactions on Parallel and Distributed Systems, 2005, 16(6), 503–515. | 仅摘要 · [里斯本大学论文记录](https://researchportal.ulisboa.pt/en/publications/communication-contention-in-task-scheduling/) Abstract 中拓扑图、边调度、路由及因果性部分。D4 §2.3 亦引用该文 |
| D6 | A. Radulescu、A. J. C. van Gemund. [Low-cost task scheduling for distributed-memory machines](https://doi.org/10.1109/TPDS.2002.1011417). IEEE Transactions on Parallel and Distributed Systems, 2002, 13(6), 648–658. | 仅摘要 · [公开摘要](https://www.researchgate.net/publication/3300653_Low-cost_task_scheduling_for_distributed-memory_machines) 中 LSSP、MCP 示例与 LSDP 扩展。期刊定理与并列处理待核 |
| D7 | Hanyu Shi、Junjie Hu、Hong Xu、Junjie Li、Jiarui Peng、Huifeng Wu. [Dynamic contention-aware workflow scheduling on shared bus-based CPU-FPGA heterogeneous computing systems](https://doi.org/10.1016/j.eswa.2025.130421). Expert Systems with Applications, 2026, 300, 130421. | 仅摘要 · [出版页 Abstract 第 1～4 段](https://www.sciencedirect.com/science/article/abs/pii/S0957417425040369)，分别说明系统、MP-DCA、TPMHA 和评估对象 |
| D8 | Liang Sun、Wu Le、Zhenhong Jia、Yunying Shi、Xiaohui Huang、Hui Zhao. [Joint Task-Server Lookahead Scheduling for DAG Workflows in Heterogeneous Computing Power Networks](https://doi.org/10.3390/app162311641). Applied Sciences, 2026, 16(23), 11641. | 正文 · [期刊全文](https://www.mdpi.com/2076-3417/16/23/11641) §3.3、§4.3 的候选上限与成本、§5.8 表 8、§5.9 敏感性分析 |

## 判据、决策保证和计时范围

令 `n` 为任务数，`e` 为依赖边数，`p` 为处理器数。复杂度按各文符号换写，不能据此推导本项目的日历操作代价。T 是宿主机规划耗时，M 是独立重放的模拟工期。“未核”表示本次可核对的段落不足以确定该项。

| 编号 | 模型与判据 | 决策保证及对本项目的含义 | 原文复杂度与计时对象 |
|---|---|---|---|
| D1 | 异构处理器，跨处理器通信采用边代价。HEFT 按向上秩排序并逐位置插空求最小 EFT。CPOP 用双向秩，关键路径固定到累计计算代价最小的处理器。 | 给出各自的启发式选择规则。HEFT 的任务同秩可随机处理。不能从这里推出确定性并列和链路预约相同。 | 两者原文均报 `O(ep)`，HEFT 稠密图为 `O(n²p)`。图 7 按图规模比较算法平均运行时间，未核预热和分项边界。 |
| D2 | 异构任务图。用忽略处理器可用性的乐观后继代价表 OCT 排任务，逐处理器插空后最小化 `EFT + OCT`。 | 改变评估目标。即使表中成本乐观，加入后继代价的总分也可能超过当前任务真实 EFT，不能用来证明该任务必败。 | 原文报 `O(n²p)`。摘要比较调度长度比、效率和最佳频率，端到端 T 口径未核。 |
| D3 | 任意异构处理器与链路，将依赖排到链路上，比较八种任务优先级。 | 是 Full 的算法来源之一。变更优先级可改变前缀，不能据此要求与固定 HEFT 顺序的 Full 一致。 | 摘要和章节片段支持优先级与计划质量比较。具体复杂度及宿主计时未核，D4 另给相关阶段的界。 |
| D4 | CA-LS 比较处理器时逐一安排入边并撤销。论文主算法 CA-D 还允许任务复制和选择来源实例。实验含理想交换机、单端口全双工与半双工情形。 | 临排隔离已有明确先例。CA-D 扩大可选动作。所核临排流程没有给出跳过候选仍保留指定 Full 获胜日历的证明。 | 令 `R` 为原文合计寻路及路径长度的代价因子。插空式竞争列表调度**第二阶段**为 `O(n² + pe²R)`。§5.2 用顺序执行长度除以计划长度，衡量计划质量。 |
| D5 | 拓扑图覆盖端点与网络竞争，按链路安排通信，讨论路由与因果约束。 | 支持把链路作为竞争资源。摘要不足以确认与本项目逐跳存储转发、浮点时间、既有预约及同刻顺序完全一致。 | 摘要提及边调度分析。复杂度公式与计时边界未核。 |
| D6 | 分布式内存机的编译期列表调度。降低任务与处理器选择开销，以 MCP 为例并扩展到部分动态优先级算法。 | 摘要提出保留原选择判据、取得相近性能。逐步复现特定并列赢家、计算与通信日历需另证。 | 面向算法开销。期刊正文复杂度、具体计时范围与等价条件未核。 |
| D7 | CPU–FPGA 共享总线。MP-DCA 加速动态竞争下的工期估计，TPMHA 据此优化调度。 | 估计精度和排程质量是该文的评价对象。不能从估计加速推导 HCDS 跳过候选后的逐项等价。 | 摘要分开报告工期估计速度、准确性和归一化工期。复杂度、端到端规划计时边界未核。 |
| D8 | 异构服务器、带宽与时延。JS-MPR 屏蔽不可行动作后按 PEFT 预选至多 6 个任务与服务器组合，推演重排后留 2 个供策略决策。 | 预算会改变可选动作，未见保留全量最小 EFT 赢家的保证。可借鉴候选数敏感性分析。 | 仅每步推演部分 `O(C × C_roll)`，`C ≤ 6`，单次代价随剩余图变化。整图推断墙钟和每步时延分列，排除训练、载入检查点、建数据集和初始化。 |

## 最近方法能否处理项目反例

### D3、D4 的临排与末跳过载

[D4 p.81](https://www2.ic.uff.br/~boeres/slides_AP/papers2012/ContentionAwareSchedSinnen2011.pdf#page=5) 以两条入边说明如何沿路径试排、计算输入到齐时刻，并在考察下一处理器前移除临时通信。p.82 的 CA-LS 对照关闭任务复制。该页还把经典 D 和 LS 的处理器及任务顺序固定，再在竞争模型下重新安排边。这里有两处直接重合，分别是试排的隔离和固定计算方案后的通信复算。HCDS 的[独立重放](../system_model.md)还规定每跳实际申请时刻和同刻事件次序。D4 §2.3 把链路细节交给其文献 [27]，不能据此认定双方采用相同的转发方式或同刻规则。

把临排思路放入[项目手算例](../algorithm_plan.md#step-84-多时间窗容量剪枝)，按 HCDS 给定顺序和时长执行。上界为 12 s、计算耗时为 2 s。三份输入在共同末跳的释放时刻和服务时长分别为 `(1,1)、(7,2)、(7,2)`。完整插空能排出 `[1,2)、[7,9)、[9,11)`，得 EFT 为 13 s。把第三份改为 `(7,1)` 时 EFT 为 12 s，较小处理器编号仍可能赢。这是项目条件下的手算，未运行外部作者程序。

因此全量试排能区分败者与并列，关键是**能否在支付完整试排成本之前区分**。第一例在 `[7,10)` 需要 4 s 而仅有 3 s，第二例恰好相等。只核对总窗会漏掉第一次过载。若早停仅在实际排出超过截止时间的一跳时触发，本例直到最后一跳才有证据，多窗检验有机会省掉此前的插空。该例只能证明判别时机可能不同。多窗是否更快，仍需与单次收紧窗口、按跳早停和未剪枝 Full 分别计时。

### D6 的低成本选择与异构处理器

D6 的同作者在较早的 [Delft 技术报告 *On the Complexity of List Scheduling Algorithms for Distributed-Memory Systems*，1999，PDF 第 14 页](https://citeseerx.ist.psu.edu/document?doi=7e0ef2bd5a53df0de750093f01a6669a0c454e48&repid=rep1&type=pdf#page=14) 的 `SelectProcessor` 中比较最后一条消息的发送处理器和最早空闲的处理器，选择启动更早者。这里只检验直接移用该规则的风险，D6 期刊版是否沿用其全部假设仍待核实。

设一个给定规划前缀中，A 在 1 s 完成唯一前驱，B 从 0 s 起空闲，C 忙到 2 s。跨处理器输入各需 1 s，无链路排队。当前任务在 A、B、C 分别需 10、10、1 s。三处 EFT 分别为 11、12、3 s。仅考察发送者 A 和最早空闲者 B 会漏掉 C。此例说明异构速度能打破这种候选缩减在本模型中的适用性。它是前缀级手算，未主张原论文的模型出现错误。

## 后续验证范围

- **同决策加速。** 只把原 Full 作为等价参照。保留仅排序、无排队下界、单窗容量和计算槽截止对照，单独启停寻路缓存、部分试排早停及多窗判断。复核每个严格判败证据、原应暴露的错误、并列保留、获选预约和重放。记录部分试排已处理的输入与跳，另计筛选成本。参见[公平计时方案](../experiment_plan.md#step-82-强对照与公平计时)。
- **自适应选择。** D8 提示候选数与后续推演成本应分别测量。HCDS 只能决定是否支付某项检查的成本。证据不足就试排，包括排名靠后的处理器。测试强制跳过检查时应保留所有胜者和日历。
- **改变放置的算法。** D2 可作为后续放置质量对照。D3、D4 可在明确优先级、路由、预约、插空、并列及重放差异后做模型适配。补齐 D3、D5、D6 的全文和原始假设前，不能称为严格复现，不能据此主张首次实现低成本列表调度。本次检索也不足以排除在其他术语下已有等价早停方法。
