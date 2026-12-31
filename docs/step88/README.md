# Step 8.8 · 通信竞争感知 DAG 调度中更强的剪枝何时值得使用

**[英文论文 · 11 页 PDF](paper.pdf)** · [LaTeX 源码](paper.tex) · [主张与证据](claims.md) · [投稿核对单](submission.md)

这是独立的可审阅稿，未向期刊、会议或预印本网站投递。[原毕设稿](../step7/README.md)和[独立留出归档](../step87_results.md)不变。作者、资助、冲突、AI 工具版本和全体批准尚待本人核实。暂按 Algorithms 初投要求准备，选刊尚未确定。

**核心论点。** 以固定路径和不可移动的旧预约为前提，先证明某个位置无法追平当前赢家，再省去其试排。一个严格过载窗就足够。打平时较小的处理器编号仍可能胜出。两套构建在 184 个配置上都与原 Full 逐步等价。多窗追加了 688 次排除，但两套构建的主组均慢于紧单窗。自适应第二级一次也没开，不能把相对仅下界的局部收益归功于多窗。建议保留 capacity 作为强固定对照。

## 阅读路线

| 论文部分 | 复核材料 |
|---|---|
| §2 的研究定位与先例 | [11 条书目原文核查与局限](references.md)和[引用数据](references.json) |
| §3 的必要条件、浮点边界、定理和反例 | [中文证明笔记](proof_notes.md)、[判败与打平双例](data/witness.csv) |
| §3.6～§5 的实验、反证和外推范围 | [归档重建与漏判纠正](evidence.md)、[英文复现说明](reproduction.md)、[英文数据字典](supplement.md) |
| 稿件材料 | [英文附信草稿](cover_letter.md)、[作者核实表](author_form.md)、[核对单](submission.md)。个人信息和签字留在公开仓库外 |

| 图表 | 可视化与数据 |
|---|---|
| 图 1　共享末跳的局部过载与等容量 | [PDF](figures/witness.pdf) · [600 dpi PNG](figures/witness.png) · [源数据](data/witness.csv) |
| 图 2　八个预定比较及调整区间 | [PDF](figures/ratios.pdf) · [600 dpi PNG](figures/ratios.png) · [源数据](data/main.csv) |
| 图 3　新增排除与时间比 | [PDF](figures/cases.pdf) · [600 dpi PNG](figures/cases.png) · [240 个点](data/cases.csv) |
| 表 1～3 | [工作量](data/workload.csv) · [主检验](data/main.csv) · [216 行全部对照](data/contrasts.csv) |
| 反例与消融 | [24 行退化案例](data/regressions.csv) · [两级启用分母](data/gates.csv) |

## 只读核验

从仓库根目录运行。前两条用 Python 3.10+ 标准库，末条需 pytest。第一条从压缩记录核对两个构建，包括按基础图重采样、零差异、机会勘误和跨构建逐字节比较。第二条核对两张绘图源表、三张论文表、引文覆盖和源文件指纹。两条命令都不修改历史观测。

```sh
python -B examples/paper88_data.py --check
python -B examples/paper88.py --check
python -B -m pytest -p no:cacheprovider -q examples/test_paper88_data.py examples/test_paper88.py
```

## 重建和打包

可直接从现成 TeX 和矢量图编译。出图使用 Matplotlib 3.11.0，排版用 Tectonic 0.17.0，首次编译可能需要下载标准宏包。以下脚本由 Python 创建输出目录，第一条会生成独立的 ZIP 文件。第二条在新目录解压源码，请勿覆盖自己的工作稿。

```sh
python -B examples/paper88.py --package build-step88/review
python -m zipfile -e build-step88/review/manuscript.zip build-step88/unpacked
tectonic --untrusted build-step88/unpacked/paper.tex
python -B examples/paper88.py --compare-pdf build-step88/unpacked/paper.pdf
```

最后一条额外需要 PyMuPDF，逐页比较抽取文字和渲染像素，核对 11 个文献网址。相同排版环境应匹配 11 页。文件创建时间不同不影响核验。若更换字体、排版引擎或宏包，需人工确认差异，不能无条件刷新参考 PDF。

需要从原始数据完全重新出图时，在独立工作副本先运行以下两条，再编译。会覆盖本阶段派生表、图、TeX 输入与 [SHA-256 清单](exhibits.json)，不会修改历史归档。用 git diff 核查差异，只有正文和输出审阅一致才同步 PDF。PNG 与矢量 PDF 字节可能受绘图版本影响。

```sh
python -B examples/paper88_data.py
python -B examples/paper88.py --build
```

本地总包 HCDS-Step88-review.zip 含工作稿、核查笔记和三个分包。manuscript.zip 仅供独立编译，figures.zip 仅含三张 PNG，supplement.zip 含七张源表及英文复现说明。第三方原始记录、旧算法和原始计时通过不可变的[归档提交](https://github.com/ajsjsjjbshshsj/HCDS/tree/601725e86654b23feee9768e578b9cd023c0d700/examples/step87)访问。总包内的作者表和中文工作笔记不应作为稿件上传。
