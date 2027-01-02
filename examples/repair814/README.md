# Step 8.14　多跳通信申请次序修正

[算法与安全证明](../../docs/step814_algorithm.md) · [冻结协议](../../docs/step814_protocol.md) · [结果](../../docs/step814_results.md) · [同时区间](../../docs/step814_tables.md) · [冻结版本 ec3e4f1](https://github.com/ajsjsjjbshshsj/HCDS/commit/ec3e4f19b66d8179920fe73ee61e083b6a6b52c2)

## 从原始记录复算

在仓库根目录执行，Python 3.10 以上。前四条仅需标准库。report814 用按时间键全局排序的 Python 实现独立重建分链路 Kahn 版本的每次更新和早停证据，随后复算全部配对统计。去掉 --check 可重新生成派生表。最后一条重绘 PNG 与 PDF，需要 Matplotlib。

```sh
python -B examples/repair814/dev814.py
python -B examples/repair814/report814.py --check
python -B examples/repair814/chains814.py --check
python -B examples/repair814/summary814.py --check
python -B -m pytest -p no:cacheprovider -q examples/repair814
python -B examples/repair814/figure814.py
```

开发对照在上一轮机架网络上预期错误数 900、558、248、0。独立集共 96 个基础图、384 个配置，49 法合计 18,816 项结果、34,944 行逐轮审计、2,304 个多机计划、24,576 项计时。程序只读旧归档。所有派生表都须可从本目录原始记录和锁定的前期数据重建。

## 独立 C++17 工程和手算测试

```sh
cmake -S examples/repair814 -B build-repair -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_TRY_COMPILE_CONFIGURATION=Release
cmake --build build-repair --parallel 6
ctest --test-dir build-repair -C Release --output-on-failure
./build-repair/test814 cascade
./build-repair/test814 regression
```

MSVC 使用开发者终端，Windows 可补 .exe。cascade 中 0→5 的长消息先于 1→3 的短消息申请第一链路，改变第二链路上 1→3 与 2→4 的先后。第一遍得到 11 秒，按新次序重算得到 9 秒。若第二跳同刻则源 1 先行。regression 核对旧图的十轮传播、ca_topo 和 rank_q 恢复。正常退出码为 0。

## 构建复核与独立复测

```sh
./build-repair/develop814 build-repair/dev.csv
./build-repair/study814 catalog build-repair/check
./build-repair/study814 audit build-repair/check
python -B examples/repair814/compare814.py build-repair/check

python -B examples/repair814/study814.py run build-repair/study814 build-repair/new-run
python -B examples/repair814/compare814.py build-repair/new-run
```

dev.csv 与 [development.csv](development.csv) 按行对照。第一组不含计时，应核对九份确定性记录。第二组需单配置 Release 和空闲主机，输出目录必须尚不存在，程序记录实际 HEAD 和二进制摘要。正式归档的 --check 只接受冻结提交。不得覆盖旧时钟。

## 字段字典

| 数据 | 定义 |
|---|---|
| [manifest.csv](manifest.csv)、[lock.json](lock.json)、[run.json](archive/run.json) | 配置、基础组、拓扑、规模、目标和实测 CCR、输入摘要、冻结源码与环境。dag、design、plans、trace、features、runs、time1、time2 沿用 [8.13 字段](../critical813/README.md#数据字典)。predicted 仍为原规划值 P |
| [开发](development.csv) | 旧图轮号 0～5 依次为 full、ca_topo、wave、rank_q、topo_q、wave_q。hops 为跳数，first、once、twice、final 为首轮、一次修正、两次修正、稳定的工期，passes 含首轮 |
| [传播](archive/passes.csv.gz) | case、round、pass 为配置、轮名、从零开始的扫描号。end 为本轮最大任务完成秒数，drops 为申请键相邻下降次数，dirty 为含下降的链路数。末行两者必须为零 |
| [逐轮](archive/rounds.csv.gz)、[新停止证据](archive/bounds.csv.gz) | 按 case、engine、round 对齐。新目标 risk=score−P 允许负值，截断风险和分值填零。stop 0 完整、1 规划前缀、2 规划后继、3 资源总量、4 忽略等待的路径与后继截止。path 为最后已排任务的无等待结束，load 为最大保守资源量，两者仅 repair_stop 计算。sweeps 是执行的传播次数，单机与截断填 0 |
| [预测](tables/predictions.csv) | n 为多机计划数。wrong 为工期不同数，residual 为仍有申请下降数。mae、p95、maximum 为绝对误差的均值、95 分位及最大模拟秒数，最长扫描定位到配置与轮 |
| [配对](tables/effects.csv)、[计时](tables/timing.csv) | n 为配置数，groups 为基础图数。a、b 在 E 为平均绝对误差，M 为模拟工期中位秒数，T 为宿主调度中位微秒数。effect 为 E 差或 M、T 组等权比，reduction 为 E 差或 1−1/比。lo/hi 为名义区间，adjlo/adjhi 为同时区间。support 空白为描述性。phase 为两个进程合并或单进程。p95、max_loss 为目标相对参照的损失，E 用秒差。max_delta 为最大原单位差 |
| [覆盖](tables/coverage.csv)、[选择](tables/decisions.csv)、[实际关键链](tables/critical.csv) | trials、probes、excluded、skipped 分别为完整位置、接收位置探测、位置排除和截断未访位置。stop_k 按轮计，stopped_cases 按配置计。选择表保留各消融轮名和相对主方法多花的模拟秒数。按层、网络、参照取极端配置，关键链事件沿用 8.9 字段，并列只回溯一条实际紧链 |
| [传播过程](tables/behavior.csv) | 每个多机轮一行。worsened 表示至少一次更新扩大了与最终值的差，false_plateau 表示连续两次相同但仍非最终值。link_updates 为重排链路次数之和。两项都是事后诊断 |
