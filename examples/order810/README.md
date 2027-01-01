# Step 8.10　调度顺序和未来通信竞争

[实验报告](../../docs/step810_results.md) · [算法](../../docs/step810_algorithm.md) · [冻结协议](../../docs/step810_protocol.md) · [冻结版本](https://github.com/ajsjsjjbshshsj/HCDS/commit/c4bd7b8fb4f4813f8a1511b963668b801fa1dc1f) · [图表](../../docs/step810_effects.pdf)

## 复核现有结果

在仓库根目录运行，Python 3.10 以上。表格复算只用标准库。测试需要 pytest，重绘需要 Matplotlib。复用 [8.9 的重放检查](../placement89/verify89.py)和关键链回溯，不启动调度器。

```sh
python -B examples/order810/inputs810.py
python -B examples/order810/report810.py --check
python -B examples/order810/chains810.py --check
python -B -m pytest -q -p no:cacheprovider examples/order810
```

预期为 12 份来源、400 例、8,000 次运行、6,066 份去重时间线、307,116 条选择、12,800 对计时和 16 个配置的 6,561 个关键事件。核对解压记录、组内预算和名义及调整区间。去掉两个 --check 会重新生成 tables，运行 `python -B examples/order810/figure810.py` 会重新导出图表。

## 构建和最小示例

C++17，CMake 3.16 以上，Ninja，Release。MSVC 在 x64 开发者终端执行。独立目标在一个翻译单元引入原 8.9 和 Full 的试排函数，排除后者的单独目标，保留旧源码锁。Windows 执行文件可加 .exe。

```sh
cmake -S examples/order810 -B build-order -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_TRY_COMPILE_CONFIGURATION=Release
cmake --build build-order --parallel 6
ctest --test-dir build-order -C Release --output-on-failure
./build-order/study810 demo build-order/example examples/placement89/public
```

7 项 CTest 覆盖单跳、双跳、排序、打平、无效时间、同机、零字节、两种旧算法的逐步差分和演示。path 手算从 14 s 到 11 s，relay 从 13 s 到 11 s。演示读取旧配置 general_890129_rack_p4，runs.csv 的 full 与 guard6 都为 1,584.0205078125 s，both 为 2,047.474609375 s。开发复跑用 dev 取代 demo，旧 348 例仅作开发和回归。

## 独立重编与重测

必须另设空输出目录。catalog 不做调度，audit 不采集时钟。用独立编译器重建后，可以逐字节对照决定性记录。文本行尾按脚本规则处理，若出现跨平台浮点或序列化差异先定位原因。

```sh
./build-order/study810 catalog build-order/audit examples/order810/public
./build-order/study810 audit build-order/audit examples/order810/public
python -B examples/order810/compare810.py build-order/audit
```

正式批次采用 MSVC 19.44 和单配置 Ninja，编译器及二进制摘要见 [run.json](archive/run.json)。两个独立进程计时，GCC 16.2 仅复查确定性记录。若需重测，在冻结提交 c4bd7b8 或文件锁一致的版本执行下列命令。run 记录实际 HEAD，复测时间不要求相同。报告的 --check 只接受原冻结归档。

```sh
python -B examples/order810/study810.py freeze build-order/study810 build-order/catalog
python -B examples/order810/study810.py run build-order/study810 build-order/new-run
python -B examples/order810/compare810.py build-order/new-run
```

## 数据字典

| 文件 | 字段和口径 |
|---|---|
| [来源](public/manifest.csv)、[索引](public/sources.json) | 原始 WfInstances 在 public/upstream 中无损 gzip。锁定 URL、原字节摘要、图摘要、缺失内存数和原始规模。转换沿用 [Step 8.9 数据格式](../placement89/README.md#数据字典)。2027-01-01 重新编号和转换，保留[上游许可](../placement89/public/upstream/LICENSE)与 [GPL 文本](../placement89/public/upstream/COPYING) |
| [清单](manifest.csv)、[输入](archive/dag.txt.gz)、[源码锁](lock.json) | case 为唯一配置，group 为基础图，family 为层，network 为拓扑，tail 固定 na，seed 是随机种子，公开组用 0 占位。target=0 表示原建模带宽，ccr 为实际值。shape 校验编号边集，input 校验全部输入。design.csv 为追加摘要前的清单 |
| [开发表](development.csv.gz)、[正式表](archive/runs.csv.gz) | 每配置每方法一行。trace 指向时间线。makespan、compute、service、wait 单位模拟秒，utilization = service / (有向链路条数 × makespan)。trials 仅统计 8.9、九个单轮与三个组合的完整候选试排。probes 为后继位置假设探测数，delayed 为候选探测中受假设积压影响的跳数。六轮取总量。predicted 为规划结束最大值，pick 为所选轮名，未采集时用空、0 或 na |
| [选择](archive/choices.csv.gz)、[事件](archive/trace.txt.gz) | step 从 0 编号。task、eft、chosen 分别为任务、局部最早完成处理器和获选处理器。eft_s、chosen_s 为其当前 EFT，base_score、score 为对应预测评分。只记录九个单轮。六轮引用已经逐项验证的子计划。trace 沿用 [8.9 事件字段](../placement89/README.md#数据字典)，静态计划按映射与槽序去重 |
| [计时一](archive/time1.csv.gz)、[计时二](archive/time2.csv.gz)、[成本](tables/cost.csv) | phase 为进程，round 为轮次，order 为先后。a_ns、b_ns 指方法名对应的纳秒。汇总时间为微秒。median_R 为逐例 A/B 的中位数。order_flips 与 process_flips 为按先后或进程分开后耗时差变号例数 |
| [效应](tables/effects.csv)、[覆盖](tables/coverage.csv) | ratio 是组等权 A/B，reduction 是 1−1/ratio。lo、hi 是比值的 95% 区间，adjlo、adjhi 是校正区间。support 仅用于 18 项正式检验。wins、ties、losses 从 B 看。over10 严格超过 10%。p95、max_loss 为 B/A−1 的分位与最大值，max_seconds 为 B−A 最大值。coverage 的 changed、moves 对最终获选单轮统计偏离局部 EFT 的配置及步数，single 为单机配置数 |
| [门槛](tables/margin.csv)、[关键链](tables/critical.csv) | 各轮选中数、拦截至 Full 的次数 blocked、避免损失 saved、持平 flat、错失改善 missed。关键链的 event 为任务或传输跳，resource 为处理器或链路，cause 为原点、依赖、计算槽或链路，start/end 单位模拟秒。子层不可与父层相加 |
