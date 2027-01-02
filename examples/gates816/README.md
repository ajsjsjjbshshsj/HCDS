# Step 8.16　自适应 J 与 S

[算法与等价性](../../docs/step816_algorithm.md) · [协议](../../docs/step816_protocol.md) · [结果](../../docs/step816_results.md) · [配对表](../../docs/step816_tables.md) · [冻结版本 789fb0f](https://github.com/ajsjsjjbshshsj/HCDS/commit/789fb0f60064f9c799614e5804ed676498498517)

## C++17 独立构建

在仓库根目录运行。MSVC 可用开发者终端，Windows 下按需补 .exe。

```sh
cmake -S examples/gates816 -B build-gates -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_TRY_COMPILE_CONFIGURATION=Release
cmake --build build-gates --parallel 6
ctest --test-dir build-gates -C Release --output-on-failure --no-tests=error
./build-gates/test816 threshold
./build-gates/test816 multihop
```

期望五项通过。8 任务中 2 个符合条件的单输入分支可以开启 J，9 任务中 2 个需要 B ≤ 3U/8 才开启。B=16 时原规划值 17 恰好打平额外门槛，不检查路径。超过 17 时还要确有多跳才允许 S。另测数值回退、打平胜者和旧图九组合逐位置差分。

## 从归档重建

Python 3.10 以上，前四条仅用标准库。去掉 --check 可重建派生表和 Markdown。图形依赖 Matplotlib。

```sh
python -B examples/gates816/dev816.py
python -B examples/gates816/report816.py --check
python -B examples/gates816/chains816.py --check
python -B examples/gates816/summary816.py --check
python -B examples/gates816/figure816.py
python -B -m pytest -p no:cacheprovider -q examples/gates816
```

[verify816.py](verify816.py) 从归档重建输入清单、传播、计时配对和重放。预期 416 个配置、12,896 项结果、46,592 行逐轮记录、22,464 行开关及 39,936 个正时钟。[check816.py](check816.py) 在同轮同前缀下重算每个开关和证据，并将每轮实际轨迹与相应固定组合核对。C++ 审计检查已访问位置与预约，未截断的完整分值只在审计和事后复算中用来验证判败。

```sh
./build-gates/study816 catalog build-gates/check
./build-gates/study816 audit build-gates/check
python -B examples/gates816/compare816.py build-gates/check
python -B examples/gates816/study816.py run build-gates/study816 build-gates/new-run
python -B examples/gates816/compare816.py build-gates/new-run
```

前三条复核九份确定性记录。后两条独立复测，需单配置 Release、空闲机器和全新目录。两次 Windows 正式计时各固定本线程至进程允许的最低编号 CPU，退出后不保留设置。其他平台可运行复测，无法直接等同正式时钟。--check 只接受冻结提交的归档和一致的掩码。禁止覆盖归档。

## 字段字典

| 文件 | 说明 |
|---|---|
| [manifest.csv](manifest.csv)、[lock.json](lock.json)、[run.json](archive/run.json) | 基础图与配置、任务与输入摘要、冻结源码、编译器、二进制、归档摘要、计时线程掩码。输入、计划、重放、逐轮与证据沿用 [8.15](../bounds815/README.md#字段字典)。predicted 为原始规划工期 |
| [开发表](development.csv) | 复用旧图四个固定角，按轮选择与开关相同的行。fixed 为旧 exact 记录。只用于开发，未读计时 |
| [逐轮开关](archive/gates.csv.gz) | case、engine、round 对齐逐轮证据。branches 为自动 J 实际提取的分支数，固定模式填 0。join 表示本轮执行 J，eligible_s 表示完成构造且通过预检，seal 为允许 S，inspected 为自动 S 实际检查的传输条数。未到达时填零。checks 为实际求松弛界的次数，查 certificates |
| [覆盖](tables/coverage.csv)、[差分](tables/changes.csv) | 每配置仅计六个多机轮。join、eligible_s、seal、inspected 只为九组合计。j 和 s 后用 0、1、a 表示关、开、自动，双自动为 adaptive。差分按参照工作量减目标，正值表示工作减少 |
| [机会](tables/opportunities.csv) | 每配置六行。tight 为 3U/8 条件成立。J 在 S 关闭时，对照 j1s0 与 j0s0，新增停止或任务更早停止为机会。S 在相同自动 J 下比较 jas1 与 jas0。hit、miss 分别为主方法覆盖、错过的机会。trials 与 sweeps 的 saved、missed 分别为实际和未取得的工作节省。S 的次数以实际进入传播为分母 |
| [计时](tables/timing.csv)、[敏感性](tables/sensitivity.csv) | phase 为 both 区组配对、1 或 2 单进程、pooled 旧口径。a、b 为跨配置中位耗时 μs，effect、reduction、区间、支持和尾部按[协议](../../docs/step816_protocol.md)复算。单例 loss 为相对损失，delta_us 为同区组差中位数，slower_both 要求合并及两进程均慢。combined 汇总全体，每个配置只计一次 |
| [工期](tables/effects.csv)、[选择](tables/decisions.csv)、[关键链](tables/critical.csv) | M 以模拟秒计，配对比按基础图等权。gap 为单次减完整重放值。对选择差异和极端耗时配置按 8.9 规则回溯一条实际紧链，供核对映射和重放。宿主延迟归因仍须查工作量与区组时钟 |
