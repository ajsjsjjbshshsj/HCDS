# Step 8.11　六个候选名额下的工期和开销协议

以 88cd06a 为起点。正式调度前先冻结并推送[算法](step811_algorithm.md)、实验程序、[全部输入](../examples/adaptive811/manifest.csv)和[源摘要](../examples/adaptive811/lock.json)。新输入只预检来源、结构和数值。不得按新结果换种子、修改规则或选统计层。失败须中止记录，不能补样替代。

## 开发依据

[旧 400 配置](step810_results.md)全部转开发。原保护六轮 guard6 很少采用纯 wave，已有同步例败给单机、通用例被 1.20 拦下。开发扫描对移除 wave 并纳入单机后的规则取 min(0.20, λW/(P+H))，λ 取 0、0.1、0.2、0.3、0.4、0.5、0.75、1。按各层相对 Full 最大退化不超过 5% 的最小已试系数选 0.2，此限为看过开发结果后的选择。[开发表](../examples/adaptive811/sweep.csv)由旧重放和开发银行的 P、W、H 重建，忽略银行中初探的 margin 和 score。留出时固定 λ，禁止再拟合。

## 留出边界

- [生成器](../examples/adaptive811/matrix.h)调用 8.10 的 generate(1000+i,sync)。通用 40 图用种子 811100～811139，同步 32 图用 811200～811231。按 i mod 8 是否小于 4 分别给通用目标 CCR 1/5 和同步 5/10。每图 direct、rack × 4、8 个处理器。沿用[原结构和口径](step810_protocol.md)，不同可行处理器有序对的无等待通信按边平均，除以可行处理器计算时间按任务的平均。缩放边字节取整。同步为抽象屏障。
- [公开来源](../examples/adaptive811/public/manifest.csv)取 [WfInstances 的 Nextflow legacy](https://github.com/wfcommons/WfInstances/tree/9a553f86520289f865b9d35fc64d497a414524c6/nextflow/legacy) 15 个来源，保留原始 gzip、路径、摘要、[许可](../examples/placement89/public/upstream/LICENSE)和 [GPL 文本](../examples/placement89/public/upstream/COPYING)。[转换](../examples/adaptive811/inputs811.py)沿用 Step 8.6，1000 MI/s 参考。只有 airrflow 通过严格转换。另 14 份保留拒收原因，仅作敏感性分析，零运行时间分别补 1、10 ms，零内存按缺失补十进制 1 MB。每个版本在 8 台 mixed、blocked 上做 direct/middle × 原建模带宽/调至 CCR 5。严格层 4 例，插补层分别按版本与带宽分开，各 28 例。同源版本不是独立抽样。公开层只做探索，不能据此代表原平台收益。
- 合计 87 个基础组、404 配置。查重过去 2,714 条记录的编号有向边集以及旧公开来源、摘要、应用族，不证明排除所有重编号同构。配置摘要按任务、依赖、处理器和网络逐项锁定。所有派生输入均只用一次。

## 方法和消融

同输入同重放器独立评估 27 种方法。fcfs、strict、heft、cpop、noqueue、peft 适配、serial、joint、8.9 的 both 和六个原单轮 full、ca_topo、wave、rank_q、topo_q、wave_q。保留 8.10 的 open6 与 guard6 原实现，后者先取原始 P 最小，仅当 1.20P 严格小于 Full 才换。

以完整单轮库做相同前缀的选择消融。fixed5、dynamic5 均去纯 wave，无单机，分别用 20% 和动态惩罚。dynamic6 保留原六轮。fixed_s、open_s、flat_s 用五轮加单机，惩罚分别 20%、0、5%。Full 和单机始终无惩罚。plain、cache、cut、fast 均为五轮加单机动态选择，分别无新增加速、仅跨轮路径缓存、仅两级剪枝、两者兼用。主候选 fast。先要求四者与完整库选择、映射、槽序、重放逐项零差异，保留每轮试排、探测、排除和早停记录。未触发及失败也须报告。

## 配对推断

通用、同步两层预设比较 A/fast，A 取 full、guard6、serial、peft、dynamic5、fixed_s、flat_s、open_s、dynamic6，共 18 项。M 取固定槽序独立重放的整图最后完成秒数。先按基础组内等权平均 log(M_A/M_fast)，再跨组等权平均并指数化为 R。改善为 1−1/R。每项从 Random(811701) 重新开始，有放回等量 choices 抽基础组 20,000 次，百分位线性插值给 95% 区间和双侧 Bonferroni 同时区间（每尾 0.05/36）。仅校正下界严格大于 1 才支持对应改善。其余对比和计时均作描述。逐配置报告胜平负、退化超过 10%、相对损失 p95、相对和绝对最差。两主层对 Full 和 guard6 各自最大损失不超过 10% 是研究目标。均值、尾部和相对单机表现分开判读。保留换轮、漏选和退化链，不能按事后结果选择算法。

## 独立调度计时

Windows MSVC Release 单线程顺序运行。两个独立进程用 mt19937 种子 811601、811602，各打乱输入，逐例随机预热 full、guard6、plain、cache、cut、fast 各一次，再做两对随机排列及其逆序。共 3,232 个完整区组、19,392 个正纳秒值。每例每法取八次中位数，再按上述组权计算耗时比。steady_clock 覆盖一次完整规划调用，包括预检、特征、回退、输出对象构造，不含输入准备、重放、审计、落盘与返回后销毁。四种新实现同轻量输出，旧两项按原接口含明细，端到端差异不能全归剪枝。分解 plain 到 cache、cut、fast 及缓存后剪枝。T 不加进 M。另用 GCC 独立复查确定性内容，不混算时间。
