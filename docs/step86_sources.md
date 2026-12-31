# Step 8.6　公开工作流的来源与转换

[实验计划](experiment_plan.md#step-86-规模结构与公开工作流) · [源记录和转换结果](../examples/step86/public/) · [逐实例校验表](../examples/step86/public/manifest.csv) · [转换器](../examples/workflows86.py) · [回归测试](../examples/test_workflows86.py)

## 选择与许可

四份输入均为 [WfInstances](https://github.com/wfcommons/WfInstances/tree/9a553f86520289f865b9d35fc64d497a414524c6) 收录的 Pegasus 在 Chameleon 上的公开执行记录。固定 WfFormat 1.6，仓库提交 `9a553f86520289f865b9d35fc64d497a414524c6`。本轮只选开发样本，选取 [Montage](https://github.com/wfcommons/WfInstances/tree/9a553f86520289f865b9d35fc64d497a414524c6/pegasus/montage) 中 DSS、2MASS 各一个最小任务规模实例，另选 [Seismic Cross Correlation](https://github.com/wfcommons/WfInstances/tree/9a553f86520289f865b9d35fc64d497a414524c6/pegasus/seismology) 中最小的两种信号对数量。选择依据为输入规模、任务结构与可核查性，未用调度结果筛选。没有使用统计配方生成器。上游的实际机器、队列和总工期均不作为本项目处理器配置或验收真值。

上游[仓库许可声明](https://github.com/wfcommons/WfInstances/blob/9a553f86520289f865b9d35fc64d497a414524c6/README.md#license)为 GNU LGPL v3.0。[upstream](../examples/step86/public/upstream/) 保留原文 JSON、作者字段和[许可文本](../examples/step86/public/upstream/LICENSE)，并附其援引的 [GPL v3](../examples/step86/public/upstream/COPYING)。公开数据及派生的 DAG 文本保留上游许可与署名。派生文本由 HCDS 于 2026-12-31 转换，变更包括压缩任务编号、按统一参考速度与内存约定换算、聚合文件为依赖边，不再提供原运行环境和命令行。完整来源与转换代码一同保存。

按[上游引用要求](https://github.com/wfcommons/WfInstances/blob/9a553f86520289f865b9d35fc64d497a414524c6/README.md#citing)，使用这些实例时引用 [WfInstances 数据集](https://doi.org/10.5281/zenodo.12510982) 和 Coleman 等的 [WfCommons 论文原文](https://rafaelsilva.com/files/publications/coleman2021fgcs.pdf)，[正式出版 DOI](https://doi.org/10.1016/j.future.2021.09.043)。固定提交和文件摘要指向此次使用的字节内容，数据集 DOI 用于引用项目。

## 转换与校验

对照 [WfFormat 字段定义](https://github.com/wfcommons/WfFormat/blob/017160621265bc22d8d6f1cd6f8c875e287fc292/wfcommons-schema.json)，只读取本实验需要的字段。以下检查不构成对整个 WfFormat 规范的通用验证。

1. 按 `workflow.specification.tasks` 的数组顺序以 0 起编号，保留其原始 ID 到源记录的定位。按 ID 关联 `workflow.execution.tasks`，不假定数组顺序相同。任务清单、执行清单一一对应，拒绝重复 ID、悬空引用和有环图。上游同名执行可能重复，来源由提交和相对路径确定。
2. 单任务工作量为 `runtimeInSeconds × 1000 MI/s`。参考速度 1000 MI/s 是本项目的统一假设，不能解释为源机器实测指令吞吐。原时长可能含 I/O、并行和运行时开销，作为等效单槽工作量处理。不再按 CPU 数或 MPI 规模重复乘时。缺失、非正或非有限时长均拒收。
3. 取任务 `memoryInBytes` 的进程驻留集作为需求代理，除以 1,000,000 转为十进制 MB。缺失时固定填 1 MB，不采用机器总内存。拒绝非正、非有限和超出 100,000 MB 开发上限的显式值。缺失的 360 个任务均单列，不能据本组声称验证了内存压力。
4. 逐任务检查 `parents` 与 `children` 双向一致。每条依赖 u → v 的字节数为 u 的 `outputFiles` 与 v 的 `inputFiles` 的交集中所有文件 `sizeInBytes` 之和。控制依赖保留 0 字节边。共享文件对每个直接消费者各记一次，同一边多文件聚合为一条消息。若生产者不唯一、消费了未声明依赖的内部产物或字节数为负、非整数、超出可精确表示范围，则拒收。无内部生产者的输入视为外部数据，未消费输出不产生依赖传输，不模拟存储层或缓存。
5. [C++ 读取器](../examples/step86_cases.h)独立检查任务、边、无环性与设备约束。每个实例派生 8 处理器的 direct、last、middle 三个原生比例配置和一个 middle5 敏感性配置，共 16 例。前三者保留统一开发网络的基准带宽，后者只调整带宽使预放置 CCR 为 5，保持工作量和字节数。所有派生配置只在项目离散事件模型中评价。真实执行记录和由此派生的模拟计划分开报告。

## 原始实例与核算结果

| 本地 ID 与固定源文件 | 任务 | 边 | 最大入度 | 源文件数 | 进入依赖的唯一文件 / 交付次数 | 边字节合计 | 总 MI | 内存填补数 |
|---|---:|---:|---:|---:|---:|---:|---:|---:|
| [montage_dss05](https://github.com/wfcommons/WfInstances/blob/9a553f86520289f865b9d35fc64d497a414524c6/pegasus/montage/montage-chameleon-dss-05d-001.json) | 58 | 114 | 6 | 111 | 78 / 174 | 7,139,413,893 | 5,585,811 | 58 |
| [montage_2mass005](https://github.com/wfcommons/WfInstances/blob/9a553f86520289f865b9d35fc64d497a414524c6/pegasus/montage/montage-chameleon-2mass-005d-001.json) | 58 | 114 | 6 | 111 | 78 / 174 | 549,181,584 | 221,726 | 0 |
| [seismology_100p](https://github.com/wfcommons/WfInstances/blob/9a553f86520289f865b9d35fc64d497a414524c6/pegasus/seismology/seismology-chameleon-100p-001.json) | 101 | 100 | 100 | 304 | 100 / 100 | 605,920 | 71,893 | 101 |
| [seismology_200p](https://github.com/wfcommons/WfInstances/blob/9a553f86520289f865b9d35fc64d497a414524c6/pegasus/seismology/seismology-chameleon-200p-001.json) | 201 | 200 | 200 | 604 | 200 / 200 | 1,202,624 | 147,193 | 201 |

四份源记录共 418 个任务和 528 条依赖，均通过检查，无剔除。两份 Montage 的编号拓扑相同，但服务时长和字节分布不同。共四条不同执行记录，只有三个按任务编号区分的拓扑摘要。结构摘要仅对编号和边集做哈希，未做一般图同构归一化。下一阶段不得把本轮任一源实例及其派生配置作独立留出，结构敏感性分析还应把两份 Montage 视为相关输入。Seismology 的大入度主要来自最后一次汇合，单个消息很小，不能从最大入度推断每个候选都有大量共享通信。

**手算复核。** [Montage DSS](../examples/step86/public/montage_dss05.txt) 的任务 0 执行了 534.058 s，换算为 534,058 MI。传给任务 4 的两份 FITS 文件各 53,193,600 字节，合计 106,387,200 字节。任务 5、6、12 也各自消费这两份文件。若只按唯一文件计一次会低估本模型的总需求。[Montage 2MASS](../examples/step86/public/montage_2mass005.txt) 的任务 0 实测进程驻留集 14,800,000 字节，对应 14.8 MB。[Seismology 100p](../examples/step86/public/seismology_100p.txt) 的任务 0 执行了 2.751 s，对应 2,751 MI，传给任务 100 的单个 STF 文件为 17,016 字节。

## 输入格式与离线复核

[index.txt](../examples/step86/public/index.txt) 每行一个稳定实例 ID。对应的 `ID.txt` 为 ASCII，首行是任务数 n 和边数 m，接下来的 n 行按编号列出工作量 MI 和需求 MB，最后 m 行按源、目的编号升序列出 `u v bytes`，字段用空格分隔。逐边字节应在 0 至 2⁵³−1 之间。Python 能精确转换 2⁵³，C++ 加载端的上限更保守，本批输入均低于该界限。清单同时提供源文件 SHA-256、编号拓扑摘要、转换后 DAG 摘要、外部输入与内存填补计数。以 UTF-8 原始字节校验上游 JSON，派生文本统一为 LF 后校验。

```sh
python -B examples/workflows86.py
python -B -m pytest -p no:cacheprovider -q examples/test_workflows86.py
python -B examples/workflows86.py --output build-step86/public-check
```

第一条离线重建并比对四份记录，预期输出 `validated 4 development traces` 及上游版本。第二条核对方向、单位、共享字节、控制依赖、外部文件、缺失值、循环、篡改等。第三条向新目录写出同样的六个派生文件，目录已存在时停止，不修改参考数据。
