# Step 8.15　低开销精确调度

[算法与证明](../../docs/step815_algorithm.md) · [预先协议](../../docs/step815_protocol.md) · [独立留出结果](../../docs/step815_results.md) · [分层表](../../docs/step815_tables.md) · [冻结版本 5d6c0da](https://github.com/ajsjsjjbshshsj/HCDS/commit/5d6c0dae9b20948d1bb4fca437f506567c947d40)

## 最小例与独立构建

在仓库根目录执行，Windows 可用 VS 开发者终端并为程序补 .exe。项目独立编译自己的调度入口，沿用原有离散事件模拟器与 8.14 基线。

```sh
cmake -S examples/bounds815 -B build-bounds -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_TRY_COMPILE_CONFIGURATION=Release
cmake --build build-bounds --parallel 6
ctest --test-dir build-bounds -C Release --output-on-failure --no-tests=error
./build-bounds/test815 seal
./build-bounds/test815 regression
```

五项 CTest 应全通过。seal 手算例的首次扫描、确定前缀分界和下界依次为 11、4、9 秒。已有 8 秒方案时扫描一次即可停止。已有 9 秒方案时需扫描两次，保留打平。regression 复核先超限后恢复、第三次扫描中止和单次修正错选旧例。测试通过时返回 0。

## 重建配对统计

Python 3.10 以上。前四条用标准库，去掉 --check 可从 archive/ 重建派生 CSV 和 Markdown。图形由 Matplotlib 绘制。最后一条只运行本阶段 Python 测试。

```sh
python -B examples/bounds815/dev815.py
python -B examples/bounds815/report815.py --check
python -B examples/bounds815/chains815.py --check
python -B examples/bounds815/summary815.py --check
python -B examples/bounds815/figure815.py
python -B -m pytest -p no:cacheprovider -q examples/bounds815
```

[verify815.py](verify815.py) 核对锁、原始文件、独立重放、旧基线、配对顺序和正时钟。[check815.py](check815.py) 从六个多机计划重新排序申请，使用全局排序独立重算每次传播、分界和下界，核对 9 个新版本的停止与选择。后继探测的同前缀位置级差分在 C++ audit 中执行，Python 复核预算和开关差分。预期 96 个基础图、384 配置、22,272 个调度结果、59,136 行逐轮记录和 30,720 个计时值。

## 复测

```sh
./build-bounds/develop815 build-bounds/dev.csv
./build-bounds/study815 catalog build-bounds/check
./build-bounds/study815 audit build-bounds/check
python -B examples/bounds815/compare815.py build-bounds/check

python -B examples/bounds815/study815.py run build-bounds/study815 build-bounds/new-run
python -B examples/bounds815/compare815.py build-bounds/new-run
```

第一组重建旧图开发数据及留出确定性记录。dev.csv 可与 [development.csv](development.csv) 逐行核对。compare815 比较十份非计时记录。第二组在空闲机器上以单配置 Release 执行两进程复测，需全新输出目录。程序记录实际 Git 提交和二进制摘要，时间允许因主机而变。复算归档仅接受冻结版本，禁止用复测覆盖。

## 字段字典

| 数据 | 定义 |
|---|---|
| [manifest.csv](manifest.csv)、[lock.json](lock.json)、[run.json](archive/run.json) | 基础图、配置、网络、目标和实际 CCR、图与输入摘要、源码锁、编译器、环境及归档摘要。原始输入、计划、逐跳传播、事件和计时字段沿用 [8.14](../repair814/README.md#字段字典)。runs.predicted 仍为所选方案原始规划工期 |
| [开发](development.csv) | 旧图五个开关值 0、2、4、7、8。轮与胜者编号 0～6 对应 full、ca_topo、wave、rank_q、topo_q、wave_q、serial。只列多机轮 |
| [逐轮](archive/rounds.csv.gz)、[新证据](archive/certificates.csv.gz) | case、engine、round 对齐。新组 stop 0 评估完成、3 资源量、4 路径与后继截止、5 传播中判败。incumbent 为该轮前上界。未完成的 score 和 risk 填零，不能参选。path、load、slot、fan 是最后已排任务的路径完成下界、最大保守资源量、同槽前驱和同末跳汇合下界，单位 s |
| 同表其余列 | sweeps 含首次传播，checks 为 S 的额外下界计算次数。watermark、lower 为最近一次检查的 τ 和 L，未查填零。early、saturated 是 P 的位置提前判败、当前后继已不影响比较两种触发计数，一次触发未必节省一次探测。检查不提交日历 |
| [选择](tables/decisions.csv)、[实际关键链](tables/critical.csv) | 各参照获选轮名，actual、once_actual 和 gap 为完整修正 M、单次 M 及后者减前者的模拟秒数。once_score 为该轮单次评估值。*_us 为配置中位调度微秒。对不同选择与分层极端耗时例按 8.9 口径保留一条重放紧链 |
| [工作量](tables/coverage.csv)、[开关差分](tables/changes.csv) | 每配置六个多机轮。tasks、trials、probes、excluded 是已访任务、实际位置试排、接收位置探测与位置排除数。stop 后缀为停止原因，stop0 包含完成评估的落选轮。工作量差按关闭减开启，added 为新增停止，earlier 为原已停止且任务数减少，replaced 为原 stop5 改为 3 或 4，后两者可能重叠 |
| [工期](tables/effects.csv)、[计时](tables/timing.csv) | layer 按工作负载，all 合并两种网络。phase 1、2 或 both。n 为配置数，groups 为基础图数，a、b 为跨配置中位秒数或微秒数，effect 为组等权配对比，reduction=1−1/effect，lo/hi 与 adjlo/adjhi 分别为名义与同时区间。support 空白为描述性。wins、ties、losses 按配置计。p95、max_loss 按目标除以参照减一，max_delta 取原单位差最大值。worst、absolute、best 为相对最差、绝对差最大与相对最好配置 |
| [计时敏感性](tables/sensitivity.csv) | 事后诊断。对三个参照，ref 与 exact 各列合并、进程 1、进程 2 的配置中位微秒和相对损失 loss。paired_loss 先在相同进程、轮对和方向的每个区组内取相对损失，再取八个损失的中位数。faster 为八个区组内更快的次数。正式口径保持不变 |
