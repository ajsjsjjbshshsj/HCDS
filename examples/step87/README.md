# Step 8.7 归档阅读顺序

[结论与反例](../../docs/step87_results.md) · [所有比较](../../docs/step87_tables.md) · [复现命令](../README.md#step-87-分组留出与区间复算)

**逐例漏检读 [MSVC opportunities.csv](msvc/opportunities.csv) 和 [GCC opportunities.csv](gcc/opportunities.csv)。** 每个目录的 `outcomes.csv` 是冻结程序的原样输出，仅供核对旧版本。其中 `missed` 误读未生成的计数键，恒为零，该列作废。其余字段与修正版一致。修正版从每个候选的原始标志重新计算两级机会，另以各例完整试排差和六个分组的 gates.csv 交叉核验。原始计时、计划、判败、分组表与区间不受影响。

- `history.csv` 和 `manifest.csv` 为首次运行前的排除与入组清单。算法、模型、实验配置和清单摘要见 `frozen.json`。
- `public/` 保留上游记录、许可和派生输入，见[引用与转换](../../docs/step87_sources.md)。
- `msvc/`、`gcc/` 内的 `run.json` 给出环境与原始文件校验值。`groups.csv` 与 `cases.csv` 分别是组和配置的配对统计。`work.csv`、`gates.csv`、`gains.csv` 保存工作量、条件分母与新增判败。
- 新的 `opportunities.csv` 和报告是冻结之后从原始记录派生的勘误与展示，不进入开关校准、计时和检验选择。
