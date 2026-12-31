# Step 8.7　公开工作流独立留出来源

[逐源清单与摘要](../examples/step87/public/manifest.csv) · [固定源记录](../examples/step87/public/upstream/) · [离线转换器](../examples/workflows87.py) · [防泄漏测试](../examples/test_workflows87.py) · [留出要求](experiment_plan.md#step-87-冻结与独立留出)

## 分组与选取

使用 [WfInstances](https://github.com/wfcommons/WfInstances) 收录的 Chameleon 上的 Pegasus 执行记录，固定提交 `9a553f86520289f865b9d35fc64d497a414524c6`。以提交和原相对路径标识源实例。每份执行记录是一个基础组，先划为留出，之后派生的网络、带宽配置均留在本组。记录名可能重复，不能用名称或计时轮次统计独立样本量。没有运行统计配方生成器。

只根据固定提交的文件规格选取。排除 [Step 8.6](step86_sources.md) 已用规格及其其他运行编号。按 [Montage](https://github.com/wfcommons/WfInstances/tree/9a553f86520289f865b9d35fc64d497a414524c6/pegasus/montage) 的 2MASS 和 DSS 各取随后两档规格，按 [Seismic Cross Correlation](https://github.com/wfcommons/WfInstances/tree/9a553f86520289f865b9d35fc64d497a414524c6/pegasus/seismology) 的信号对数取随后三档。每档固定 001 号。首次调度前仅静态核查文件、结构与量纲，不根据耗时、排除数或重放选样。拒收时停止，不补入下一档或下一运行编号。

| 本地 ID 与固定源文件 | 任务 | 依赖 | 最大入度 | 总 MI | 依赖总字节 | 内存填补 |
|---|---:|---:|---:|---:|---:|---:|
| [montage_2mass01](https://github.com/wfcommons/WfInstances/blob/9a553f86520289f865b9d35fc64d497a414524c6/pegasus/montage/montage-chameleon-2mass-01d-001.json) | 103 | 231 | 15 | 362,633 | 1,238,267,911 | 0 |
| [montage_2mass015](https://github.com/wfcommons/WfInstances/blob/9a553f86520289f865b9d35fc64d497a414524c6/pegasus/montage/montage-chameleon-2mass-015d-001.json) | 310 | 798 | 66 | 854,867 | 4,294,953,879 | 0 |
| [montage_dss075](https://github.com/wfcommons/WfInstances/blob/9a553f86520289f865b9d35fc64d497a414524c6/pegasus/montage/montage-chameleon-dss-075d-001.json) | 178 | 444 | 36 | 8,139,980 | 30,350,316,784 | 0 |
| [montage_dss10](https://github.com/wfcommons/WfInstances/blob/9a553f86520289f865b9d35fc64d497a414524c6/pegasus/montage/montage-chameleon-dss-10d-001.json) | 472 | 1,284 | 120 | 37,089,295 | 89,522,900,740 | 472 |
| [seismology_300p](https://github.com/wfcommons/WfInstances/blob/9a553f86520289f865b9d35fc64d497a414524c6/pegasus/seismology/seismology-chameleon-300p-001.json) | 301 | 300 | 300 | 230,298 | 1,773,728 | 301 |
| [seismology_400p](https://github.com/wfcommons/WfInstances/blob/9a553f86520289f865b9d35fc64d497a414524c6/pegasus/seismology/seismology-chameleon-400p-001.json) | 401 | 400 | 400 | 260,840 | 2,409,856 | 401 |
| [seismology_500p](https://github.com/wfcommons/WfInstances/blob/9a553f86520289f865b9d35fc64d497a414524c6/pegasus/seismology/seismology-chameleon-500p-001.json) | 501 | 500 | 500 | 288,103 | 3,057,760 | 501 |

七份记录共 2,266 个任务、3,957 条依赖，全部通过静态核查。转换器从开发原件重建排除表，逐项检查本地 ID、路径、原始字节、转换后图和编号结构的摘要或标识。七个留出组之间、与四个开发源之间均未复用。编号结构摘要由任务数和有向边集确定，不做图同构归一化。留出隔离到源实例和规格层面。两类应用及其结构模式仍与开发集有关，地震样本均为单次大汇合，不能外推到未见过的应用族。每类仅 4 或 3 组，分来源区间反映这批样本的有限变异，不能视为充分覆盖。

## 单位与最小核算

沿用 [WfFormat 1.6](https://github.com/wfcommons/WfFormat) 的[开发集转换规则](step86_sources.md#转换与校验)和[文本格式](step86_sources.md#输入格式与离线复核)。任务按声明顺序从 0 编号，以原 ID 关联运行秒数，按 1,000 MI/s 参考速度折算。按输出与输入文件交集逐消费者汇总字节，同边多个文件相加，控制依赖保留 0 字节。无内部生产者的外部输入不引入传输。内存按十进制 MB 换算，1,675 个任务缺少测量，固定填 1 MB。非法时长或内存、声明与文件关系不一致、有环、边字节不在 0 至 2⁵³−1 之间均拒收。计算、内存与网络均按模拟模型解释，无法据此评估平台实际性能或内存压力。

例如 [2MASS 01d](../examples/step87/public/montage_2mass01.txt) 的任务 0 耗时 15.712 s，内存 14,692,000 字节，折算为 15,712 MI 和 14.692 MB。向任务 7 交付两个各 4,150,080 字节的文件，边大小为 8,300,160 字节。[300p](../examples/step87/public/seismology_300p.txt) 的任务 0 耗时 2.201 s，无内存值，折算为 2,201 MI 与 1 MB。其发往任务 300 的消息有 17,016 字节。

## 复核与许可

```sh
python -B examples/workflows87.py
python -B -m pytest -p no:cacheprovider -q examples/test_workflows87.py
```

第一条离线重建 7 个留出实例并与索引、派生文本和清单逐字核对，原始 JSON 使用原字节 SHA-256，派生文本按 LF 校验。预期输出 `validated 7 holdout traces` 与提交号。第二条复核单位、分组及篡改拒收。另可指定 `--output build-step87/public-check` 输出到不存在的新目录。禁止直接覆盖归档。

依据[上游声明](https://github.com/wfcommons/WfInstances/blob/9a553f86520289f865b9d35fc64d497a414524c6/README.md#license)，公开数据及派生文本保留 GNU LGPL v3.0 与署名。归档包含作者字段、[许可原文](../examples/step87/public/upstream/LICENSE)及其援引的 [GPL v3](../examples/step87/public/upstream/COPYING)。派生文本由 HCDS 于 2026-12-31 重编号、换算单位并聚合文件依赖，省略原执行命令和宿主环境，完整原记录同时提供。按[上游引用要求](https://github.com/wfcommons/WfInstances/blob/9a553f86520289f865b9d35fc64d497a414524c6/README.md#citing)引用 [WfInstances 数据集](https://doi.org/10.5281/zenodo.12510982) 和 Coleman 等的 [WfCommons 框架论文](https://rafaelsilva.com/files/publications/coleman2021fgcs.pdf)（[出版 DOI](https://doi.org/10.1016/j.future.2021.09.043)）。
