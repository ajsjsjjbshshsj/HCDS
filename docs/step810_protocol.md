# Step 8.10　任务顺序、汇合通信与工期退化的预设协议

在分支基点 33f6104 后开发。先在原 8.9 的 348 个通用、同步和公开配置上做开发，排除 slot 探针。仅在开发数据上比较无门槛与 1.03、1.08、1.13、1.20 乘数和不同组合，也探索过固定最快接收者。保留[最终规则的开发复跑](../examples/order810/development.csv.gz)。open6 对 Full 最大退化 22.41%，1.20 在这 348 例无退化，故选最保守的已试乘数。旧结果不可当新证据。

新数据只做结构、格式、可行性与 CCR 预检。调度前提交并推送[算法](step810_algorithm.md)、本协议、[输入清单](../examples/order810/manifest.csv)、[源码锁](../examples/order810/lock.json)。禁止按重放或计时调整策略、种子、统计层或阈值。失败中止、保留日志，不用其他输入补数。

## 100 个基础组，400 个配置

- 通用 48 组。810100～810147。6～9 层，宽 8～14，随机入度上限 4 或 8，另有隔层依赖。部分层含 8 MB 需求。目标 CCR 1 或 5。
- 同步 40 组。810200～810239。4～6 轮，宽度逐轮随机取 6～18，平坦或每四项先做局部汇合，全局屏障需 2 或 8 MB。目标 CCR 5 或 10。它们抽象同步依赖，不执行真实训练。
- 上述每图用 [Step 6 的机器和网络](../examples/step6_cases.h)跑 4、8 个处理器与 direct、rack 的笛卡尔积。CCR 为对边平均的不同内存可行处理器有序对无等待传输时间除以对任务平均的可行处理器计算时间。缩放边字节并取整，原始量和随机数调用见[生成器](../examples/order810/inputs.h)。编号有向边集按基础组查重，排除过去 2,314 条记录。不保证排除任意重编号同构。
- 公开 12 组。使用 [WfInstances 9a553f8](https://github.com/wfcommons/WfInstances/tree/9a553f86520289f865b9d35fc64d497a414524c6)四个此前未用的应用族，按[来源清单](../examples/order810/public/manifest.csv)锁定原始路径和 SHA-256。各取 Makeflow BLAST 三个规模及 BWA small 的 001，Snakemake RNA-seq-star-deseq2 的 4、8、12、16 sample 无裁剪无 PCA 单对照，Varlociraptor 的 2、4、8、12 scatter。保留[上游许可](../examples/placement89/public/upstream/LICENSE)及 [GPL 文本](../examples/placement89/public/upstream/COPYING)。无损 gzip 原始记录，按[旧转换](../examples/workflows86.py)重新编号和换算，1000 MI/s 参考，缺内存补十进制 1 MB。每份 8 台，direct、middle 各跑原建模带宽和调至 CCR 5 的带宽。公开层按来源及应用族分列，只做探索。实际记录上的模拟不代表真实部署收益。

## 对照与验收

共 20 组。静态 FCFS、在线 strict、HEFT、CPOP、拓扑无排队、8.9 PEFT 适配、可容纳全部任务的最快单机串行、8.9 both、三顺序 × 三评分，另有 net6、open6、guard6。每配置独立规划并重放。rank 与 topo 无前瞻必须逐项恢复原 Full 和 ca_topo，在合并原始时间线前检查试排、槽序、预约、事件。所有正式位置全量试排，原 Full 单轮为单位。用同一模拟器重放映射和最终槽序。每张图保留规划选择、预测值、完整时间线、计算量、通信服务、等待、链路利用率和工期 M。严格在线 FCFS 单列验证可行性。只在归档时对相同静态计划去重。

**正式比较。** 以下九对分别在通用和同步两层检验，共 18 项。A/B 表示 M_A / M_B。主方案 guard6 分别对 full、both、ca_topo、peft 和同预算 net6，另检验 full/wave、rank_q/wave_q、wave/wave_q、wave_net/wave_q。每个基础组四个配置的对数比均值跨组等权，再取指数 R，缩短率为 1−1/R。按组名字典序，用 Python Random(810701) 在每对重置，choices 有放回重采样 20,000 次。按 (N−1)p 线性插值，列名义 95% 与双侧 Bonferroni 调整区间（每尾 0.05/36）。调整下限严格大于 1 才支持该对改善。六轮胜单轮不可归因于某一单项。其余分层及比较为探索。

**退化控制。** 每层单列胜平负、工期增加严格超过 10% 的个数、95 分位损失、最大相对和绝对损失及实例名。相对 Full 的最差增幅目标不超过 10%，且超限例数不高于 8.9。另对比 open6 与 guard6 各自相比 Full 的损失和回退得失。保存各层相对 Full 最好、最差、绝对损失最大以及相对三项强对照最差的关键链。最大值只对本批负责。零退化也不构成未来保证。

**规划成本。** Windows x64 MSVC Release，两独立进程种子 810601、810602，分别打乱配置、四对及先后。配对 full/guard6、both/guard6、wave/wave_q、net6/guard6。各侧各预热一次再两 AB 两 BA。先取各例两侧各八次的中位数，再报配对比中位数、顺序和进程敏感性。steady_clock 计纳秒，含全部轮次、缓存、选择和明细，不含构造输入和共用静态成本、结果析构、重放、落盘。另用 GCC 对确定性记录独立复算。T 不计入 M。
