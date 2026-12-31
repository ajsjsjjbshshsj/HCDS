# Step 8.8a · 两个未用于前期研究的公开工作流族

[八份源记录与摘要](../examples/extension/public/manifest.csv) · [离线归档](../examples/extension/public/upstream/) · [转换与排重](../examples/extension/workflows.py) · [输入测试](../examples/extension/test_workflows.py)

## 选取与独立性

固定 [WfInstances 提交 9a553f8](https://github.com/wfcommons/WfInstances/tree/9a553f86520289f865b9d35fc64d497a414524c6)。先按应用族、源规格和文件大小选取，随后只核查原始内容、单位、数量、编号结构和输入合法性。未按计算时间收益、排除数量或重放结果选样。下表是基础 DAG 清单，同一基础图派生的处理器数、拓扑和带宽变体均须归在同一个组。

- 从 [Pegasus Cycles](https://github.com/wfcommons/WfInstances/tree/9a553f86520289f865b9d35fc64d497a414524c6/pegasus/cycles) 中取名称为 `cycles-chameleon-*-9p-001.json` 的四个最小文件，按上游原始字节数升序。执行记录标注 Pegasus 4.9.3，原数据由 WRENCH 的 Pegasus 日志转换器生成。
- 从 [Snakemake PyPSA-Eur](https://github.com/wfcommons/WfInstances/tree/9a553f86520289f865b9d35fc64d497a414524c6/snakemake/PyPSA-Eur) 中取 d31-h01-c005 的四个最小 n 值，按 2、4、12、32 排序。原记录标注 Snakemake 9.27.2，以比利时电力系统模型为对象，使用 31 天、一小时分辨率、五个空间分组的共同设定。n 为源记录的情景数。该版本顶层 README 的 Snakemake 列表没有列出 PyPSA-Eur，实际来源以指定提交的目录、完整路径和记录内元数据为准。

| ID | 任务 | 依赖 | 最大入度 | 工作量合计 MI | 依赖总字节 |
|---|---:|---:|---:|---:|---:|
| [cycles_1l1c](../examples/extension/public/cycles_1l1c.txt) | 67 | 97 | 16 | 862,699 | 1,716,598 |
| [cycles_2l1c](../examples/extension/public/cycles_2l1c.txt) | 133 | 194 | 16 | 3,666,676 | 3,433,616 |
| [cycles_1l2c](../examples/extension/public/cycles_1l2c.txt) | 134 | 194 | 16 | 3,306,149 | 3,433,268 |
| [cycles_1l3c](../examples/extension/public/cycles_1l3c.txt) | 201 | 291 | 16 | 6,534,344 | 5,153,022 |
| [pypsa_n002](../examples/extension/public/pypsa_n002.txt) | 48 | 118 | 13 | 462,778.683 | 42,064,911 |
| [pypsa_n004](../examples/extension/public/pypsa_n004.txt) | 70 | 192 | 13 | 657,936.211 | 56,283,690 |
| [pypsa_n012](../examples/extension/public/pypsa_n012.txt) | 158 | 488 | 13 | 1,412,610.161 | 112,977,814 |
| [pypsa_n032](../examples/extension/public/pypsa_n032.txt) | 378 | 1,228 | 13 | 3,359,316.862 | 254,848,540 |
| 合计 | 1,189 | 2,802 | — | 20,262,509.917 | 479,911,459 |

[开发集来源](../examples/step86/public/manifest.csv)和[前次留出来源](../examples/step87/public/manifest.csv)均属于 Montage 或 Seismic Cross Correlation。新来源与这 11 份记录按应用族、ID、源路径、源文件摘要、带权文本摘要和编号结构排重。新组之间逐一比较后五项。另按 Step 8.7 的编号边规则，对照[前期 1,384 个配置](../examples/step87/history.csv)与[已用 184 个配置](../examples/step87/manifest.csv)，新组与两批历史的结构摘要无交集。摘要不消除图同构，配置数也不等于独立来源数。每族只有四个规格，同族源数据和模型相似，时间区间仅支持对这批输入的描述。不能由此推断真实集群、真实电力系统或生产应用的端到端加速。

## 转换、量纲与局限

复用[原转换器](../examples/workflows86.py)及[文本格式](step86_sources.md)。按 WfFormat 1.6 声明顺序分配任务编号，以原 ID 对齐任务和执行记录。运行秒数乘 1,000 MI/s 得到工作量，保留十进制小数。每条父子依赖的字节数为父任务输出与子任务输入交集的文件大小之和。外部源文件不计入任务间传输，同一文件有多个消费者时逐边计费，纯控制依赖保留零字节。原始命令只作归档，转换器不执行任何命令。

- cycles_1l1c 首任务 12.16 s 对应 12,160 MI，边 0→1 和 0→2 各计 37,728 字节。pypsa_n002 首任务 5.761548 s 对应 5,761.548 MI，边 0→6 计 7,189,071 字节。
- **全部 1,189 个任务都缺少任务级内存字段**，每项沿用 1 MB 占位。未用宿主机总内存代替任务占用。保留内存可行性校验，无法据此评价内存压力。原始核心数和执行环境不参与本项目的单槽模型。
- [清单](../examples/extension/public/manifest.csv)的 source_sha256 对应解压后的原始字节，dag_sha256 对应 LF 换行的带权文本。shape_sha256 使用既有公开工作流 JSON 摘要，numbered_shape_sha256 按[历史清单的编号边规则](../examples/freeze87.py)另算，两种序列化方法不能混用。

## 离线复核与许可

从仓库根目录运行，无需网络或 C++ 调度。第一条应显示八份记录通过，第二条验证换算、历史和组间排重、源文件改动和派生图改动。需要另行重建时给第一条加 `--output build-public-check`，目标必须是不存在的新目录。

```sh
python -B examples/extension/workflows.py
python -B -m pytest -p no:cacheprovider -q examples/extension/test_workflows.py
```

依据[固定版本上游声明](https://github.com/wfcommons/WfInstances/blob/9a553f86520289f865b9d35fc64d497a414524c6/README.md#license)，上游记录、派生文本保留 GNU LGPL v3.0 和原署名，附[许可](../examples/extension/public/upstream/LICENSE)及其援引的 [GPL v3](../examples/extension/public/upstream/COPYING)。2026-12-31，HCDS 将原文无损 gzip 归档，并按上述规则重编号、转换单位和汇总依赖，保留完整原件与转换源码。按[上游引用要求](https://github.com/wfcommons/WfInstances/blob/9a553f86520289f865b9d35fc64d497a414524c6/README.md#citing)引用 [WfInstances](https://doi.org/10.5281/zenodo.12510982) 与 [Coleman 等的 WfCommons 框架论文](https://doi.org/10.1016/j.future.2021.09.043)。仓库署名 DOI 与实际取样提交分列，详见[先前核查](step88/references.md)。
