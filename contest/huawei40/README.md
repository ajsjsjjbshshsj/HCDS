# 第 40 期比赛调度 · Duo Gate5

[Duo Gate5 的 35 例复测、P4 与 P5 启用条件和六组消融](gate/README.md)基于 FGD，保留 Duo 的交互和显存安全检查。运行 `python3 gate/package.py --keep-p5 build/gate` 生成 `huawei40-duo-gate5.zip`。默认 WSL 下 50 万拍空交互仍有超时风险。

[Duo FGD 的源码、测试、消融及耗时限制](fgd/README.md)基于 [Duo](duo/README.md)。运行 `python3 fgd/package.py build/fgd` 生成 `huawei40-duo-fgd.zip`。50 万轮空交互在默认 WSL 环境仍有超时风险。

[Fusion 提交源码、实测对照与复现说明](fusion/README.md) 位于独立目录。运行 `python contest/huawei40/fusion/package.py build-fusion/fusion` 生成 `huawei40-fusion.zip`。P4.0 和 wire 保持原有构建与打包方式。

比赛版独立构建，根目录的毕设工程没有新增目标或依赖。P1 在 P0 安全版的约束下为整份请求选择 GPU，保留 P0 的两种基线、判题器和原提交包。参见[比赛模型](docs/system_model.md)与 [P1 选卡、计时和反例](docs/p1.md)。

## P4.0 提交包

沿用已通过的 wire 交互入口，接入 P3.4 在线调度核心。复现方法和预算边界见 [P4.0 验证记录](docs/p4.md)。P4.0 已在平台通过，用户截图记录为 103,187,539 分。

在独立比赛工作树的 MSVC x64 开发终端执行，Linux 改用 `python3` 并去掉 `.exe` 后缀。

```powershell
cmake -S contest/huawei40 -B build-p40 -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_TRY_COMPILE_CONFIGURATION=Release
cmake --build build-p40 --config Release --parallel 6
ctest --test-dir build-p40 -C Release --output-on-failure
python contest/huawei40/run.py build-p40/hw40_judge.exe contest/huawei40/examples/p3/join.in build-p40/hw40_wire_submission.exe
python contest/huawei40/run.py build-p40/hw40_judge.exe contest/huawei40/examples/p3/join.in build-p40/hw40_p4_submission.exe
```

[汇合例](examples/p3/join.in) 预期 wire 的 V 为 45，P4.0 拆分两条分支后 V 为 25。待上传文件为 `build-p40/p4-0/huawei40-p4-0.zip`。对照包为 `build-p40/wire/huawei40-wire.zip`，两者均仅含根目录的 `Solution.cpp`。

## wire 已通过官方评测

报名阶段的 `huawei40-wire.zip` 获得 `success`，得分 **102,439,359**。将提交 `0ef9897` 的 wire 保留为已通过的对照版本。它沿用 fast 的无搜索调度器，调整了输入处理和退出逻辑。P1、P2、P3、fast 的历史回执均为 `-1 Run timeout.`，触发原因仍未确定。版本校验值和实验见[超时排查](docs/timeout.md)。

在比赛工作树的 MSVC x64 开发终端运行，Linux 改用 `python3` 并去掉 `.exe` 后缀。

```powershell
cmake -S contest/huawei40 -B build-wire -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_TRY_COMPILE_CONFIGURATION=Release
cmake --build build-wire --config Release --parallel 6
ctest --test-dir build-wire -C Release --output-on-failure
python contest/huawei40/run.py build-wire/hw40_judge.exe contest/huawei40/examples/sample.in build-wire/hw40_wire_submission.exe
```

样例首行应为 `VALID sum_D=8 max_C=5 max_F=2 V=15`。生成 `build-wire/wire/huawei40-wire.zip`，内含根目录单文件 `Solution.cpp`。对照包仍在 `build-wire/fast/`。不要用超题面的诊断输入计分。

## fast 历史对照

P1、P2、P3 均有平台 `-1 Run timeout.` 记录。当前优先验证启动、逐轮收发和退出。详见[对照实验](docs/timeout.md)。`fast` 单独使用不做试排的 P1.1 调度器，读写缓冲放在堆上，空轮一次输出，所有请求到达后一次发完后缀。旧提交入口和判题规则不变。没有证据表明平台使用极小的栈或特殊分隔符，默认 WSL 的 50 万空轮仍有超时风险。

在比赛工作树的 MSVC x64 开发终端执行，Linux 改用 `python3` 和无 `.exe` 后缀的程序。

```powershell
cmake -S contest/huawei40 -B build-fast -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_TRY_COMPILE_CONFIGURATION=Release
cmake --build build-fast --config Release --parallel 6
ctest --test-dir build-fast -C Release --output-on-failure
python contest/huawei40/run.py build-fast/hw40_judge.exe contest/huawei40/examples/sample.in build-fast/hw40_fast_submission.exe
```

预期首行是 `VALID sum_D=8 max_C=5 max_F=2 V=15`。历史包为 `build-fast/fast/huawei40-fast.zip`，根目录只有 `Solution.cpp`。工程仍用 C++17，单文件另测 C++11。此包用于查超时，不包含 P2 和 P3 的搜索。

## P3 快速验证

P3 可把同一请求的不同算子分配到不同 GPU。实际显存按张量生命周期记账，只有能排完全部已知请求的完整方案才可替换当前计划。末批前只提交下一步，末批后提交全部剩余启动。实现和实验见 [P3 设计与验证](docs/p3.md)。

在比赛工作树根目录的 MSVC x64 开发终端执行，依赖 CMake、Ninja、Python 3.10+ 和 pytest。Linux 去掉文件名中的 `.exe`，改用 `python3`。

```powershell
cmake -S contest/huawei40 -B build-p3 -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_TRY_COMPILE_CONFIGURATION=Release
cmake --build build-p3 --config Release --parallel 6
ctest --test-dir build-p3 -C Release --output-on-failure
python contest/huawei40/run.py build-p3/hw40_judge.exe contest/huawei40/examples/p3/join.in build-p3/hw40_p2_submission.exe
python contest/huawei40/run.py build-p3/hw40_judge.exe contest/huawei40/examples/p3/join.in build-p3/hw40_p3_submission.exe
python contest/huawei40/run.py build-p3/hw40_judge.exe contest/huawei40/examples/p3/copy.in build-p3/hw40_p3.exe --split
python contest/huawei40/run.py build-p3/hw40_judge.exe contest/huawei40/examples/p3/copy.in build-p3/hw40_p3_submission.exe
```

正常 CPU 预算下，[汇合例](examples/p3/join.in) 的 P2 和 P3 分别为 V=45、25。[复制例](examples/p3/copy.in) 中保守释放得 V=51，P3 得 `sum_D=16 max_C=14 max_F=1 V=31`。

提交包为 `build-p3/p3/huawei40-p3.zip`，根目录仅有 C++17 单文件 `Solution.cpp`。P2 对照包仍为 `build-p3/p2/huawei40-p2.zip`。本地 `hw40_p3` 提供 `--leaves`、`--split`、`--dynamic`、`--online` 四个累积阶段。提交程序固定采用最后一种。

**时限风险**　1 秒按单例选手进程 CPU 计算。500 ms 软截止仅控制可选计算。在默认 WSL 管道上，50 万空轮的强制收发仍会超时，未做官方平台验证。

## P2 快速验证

P2 保留 P1.1 的多卡放置和逐轮接口。请求全部到达后先生成 P1.1 完整答案，再在 CPU 软预算内试排两级优先队列和路径预留等候选。仅选择完整 V 更低的方案。详见 [P2 设计、消融和时限](docs/p2.md)。

在比赛工作树根目录的 MSVC x64 开发终端执行，需 CMake、Ninja、Python 3.10+ 和 pytest。Linux 改用 `python3`，去掉可执行文件的 `.exe`。

```powershell
cmake -S contest/huawei40 -B build-p2 -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_TRY_COMPILE_CONFIGURATION=Release
cmake --build build-p2 --config Release --parallel 6
ctest --test-dir build-p2 -C Release --output-on-failure
python contest/huawei40/run.py build-p2/hw40_judge.exe contest/huawei40/examples/p2/priority.in build-p2/hw40_p1_submission.exe
python contest/huawei40/run.py build-p2/hw40_judge.exe contest/huawei40/examples/p2/priority.in build-p2/hw40_p2_submission.exe
```

[两条不同长度的链](examples/p2/priority.in)上，P1.1 得到 `sum_D=23 max_C=12 max_F=10 V=45`。正常预算下 P2 得到 `sum_D=14 max_C=12 max_F=3 V=29`。

- 提交候选为 `build-p2/p2/huawei40-p2.zip`，根目录只有 `Solution.cpp`。命令行参数仅供本地 `hw40_p2` 使用。
- 保留 `build-p2/p1-1/huawei40-p1-1.zip` 和 `build-p2/huawei40-p0.zip` 作对照。
- CPU 预算只限制可选搜索。50 万轮交互仍有超过 1 秒的风险。不要用离线重放时间推断平台成绩。

## P1.1 快速验证

原 P1 在平台返回 `Run timeout`。P1.1 保留选卡策略，修复本地复现的四种启动和管道兼容性问题。见[新版与旧包对照](docs/p1_1.md)。尚无线上用例明细，不能据此判定平台超时已解决。

在比赛工作树根目录打开 MSVC x64 开发者终端，或用 Windows PowerShell 执行下面第一条命令。需要 Python 3.10+ 和 pytest。

```powershell
cmd.exe /d /c 'call "C:\Program Files\Microsoft Visual Studio\2022\Preview\VC\Auxiliary\Build\vcvars64.bat" && cmake -S contest/huawei40 -B build-p11 -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_TRY_COMPILE_CONFIGURATION=Release && cmake --build build-p11 --config Release && ctest --test-dir build-p11 -C Release --output-on-failure'
python contest/huawei40/run.py build-p11/hw40_judge.exe contest/huawei40/examples/balance.in build-p11/hw40_p1_submission.exe
python contest/huawei40/run.py build-p11/hw40_judge.exe contest/huawei40/examples/balance.in build-p11/hw40_submission.exe
```

同一两卡输入应分别得到 P1.1 的 V=7 和 P0 的 V=13。提交候选为 `build-p11/p1-1/huawei40-p1-1.zip`，根目录仅含 `Solution.cpp`。P0 包仍可在 `build-p11/huawei40-p0.zip` 重新生成。保留旧版 `build-p1` 供对照。提交程序只读标准输入，消融参数 `--work-only` 仅适用于本地 `hw40_p1`。

**时间风险**　提交前仍需关注长时间无请求的用例。在本机 Linux 默认进程调度下，50 万次管道往返仍超过 1 秒。不要用文件重放、单核诊断或仅用户态时间代替赛台 CPU 结论。

## P0 对照与通用构建

需要 CMake 3.16+、支持 C++17 的编译器、Python 3.10+ 和 pytest。下面的命令使用 Ninja。Python 负责测试、进程管道和打包。P0 提交源码只依赖 C++ 标准库，P1 另用系统管道读写接口。

```sh
cmake -S contest/huawei40 -B build-p0 -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_TRY_COMPILE_CONFIGURATION=Release
cmake --build build-p0 --config Release
ctest --test-dir build-p0 -C Release --output-on-failure
```

本机普通 PowerShell 可以先用下面一条命令载入 MSVC 并完成上述操作。

```powershell
cmd.exe /d /c 'call "C:\Program Files\Microsoft Visual Studio\2022\Preview\VC\Auxiliary\Build\vcvars64.bat" && cmake -S contest/huawei40 -B build-p0 -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_TRY_COMPILE_CONFIGURATION=Release && cmake --build build-p0 --config Release && ctest --test-dir build-p0 -C Release --output-on-failure'
```

构建生成 `build-p0/huawei40-p0.zip`，根目录只有 `Solution.cpp`。可用 `python -m zipfile -l build-p0/huawei40-p0.zip` 检查。打包脚本合并交互程序的源码，CMake 还会将该单文件独立编译成 `hw40_submission`。不上传程序，不生成二进制提交包。平台限制为 60 秒一次、每天最多 15 次。

## 跑一次

以下为 P0 的 PowerShell 示例。若使用 P1.1 的构建目录，把 `build-p0` 换成 `build-p11` 即可使用原基线。Linux 下去掉 `.exe`，使用 `python3`。在 Windows 多配置构建中可执行文件位于构建目录的 `Release` 子目录。

```powershell
# 重放题面给出的答案
.\build-p0\hw40_judge.exe contest/huawei40/examples/sample.in contest/huawei40/examples/sample.out

# 真正双向交互，运行提交包中的程序，保存逐轮回答到新文件
python contest/huawei40/run.py --save build-p0/safe.out build-p0/hw40_judge.exe contest/huawei40/examples/sample.in build-p0/hw40_submission.exe

# 对照逐字版，或把末尾的 --literal 改成 --safe
python contest/huawei40/run.py build-p0/hw40_judge.exe contest/huawei40/examples/sample.in build-p0/hw40_solver.exe --literal

# 换用本地保存的回答复核
.\build-p0\hw40_judge.exe contest/huawei40/examples/sample.in build-p0/safe.out
```

`--save` 路径已存在时拒绝覆盖。也可将最后的参赛程序替换为其他可执行文件和参数。只运行自己信任的本地程序。运行器直接连接两个进程的管道。默认 30 秒墙钟超时用来检测卡死，`--timeout` 放在判题器路径之前。该保护不能复现比赛平台的 CPU 或内存限制。

### 结果与计分口径

样例答案回放预期为

```text
VALID sum_D=8 max_C=5 max_F=2 V=15
V_literal=18 score_vs_literal=1.166666667
V_safe=15 score_vs_safe=1.000000000
GPU 1 peak_memory=5 peak_concurrency=2
```

| 参照 | 行为 | 样例自身的 V |
| --- | --- | ---: |
| `--literal` | 按题面先接纳，再返还本步完成算子的输入预留 | 18 |
| `--safe`，P0 默认模式 | 先返还本步完成算子的输入预留，再为下一步接纳。全部请求到达后一次提交余下计划 | 15 |

两列相对分数分别用对应参照作为分母，均为本地估计。样例第 2 步 A2 结束，返还一个单位预留。逐字版此轮已经检查过接纳，因此 B1 第 4 步才启动。安全版可在第 3 步启动 B1。样例给的是一份合法答案，题面没有给出官方基线的具体输出。

- [显存刚好占满](examples/tight.in) 时逐字版会错过启动上限。对合法提交显示 `V_literal=NA score_vs_literal=NA`，安全版 V 为 13。若直接运行逐字版，不能补全计划，判为非法。
- [两卡反例](examples/balance.in) 的两份请求会被基线放在同一张卡上，V 为 13。[手工分卡答案](examples/balance.out) 的 V 为 7，得分约 1.461538462。P0 没有引入负载均衡策略。

## 本地文件和在线协议

- 算例使用题面格式。前两行分别给出 `N K B`、K 个显存容量。后面按时间递增提供 `t 到达数`，每个请求接 `id 算子数 边数`、一行各算子时长和若干行 `u v 张量大小`。文件可以省略空轮，必须包含全部请求。[样例](examples/sample.in) 与题面读入部分一致。
- `hw40_judge CASE --interact [SAVE]` 逐步发送当前请求，补齐省略的空轮，不提前透露后续请求。标准输出仅用于协议，诊断和结果写到标准错误。不要把稀疏算例直接重定向给参赛程序。
- 参赛程序每轮先读完输入，再输出一行条数及对应数量的 `id v S k`，换行并刷新。无决策也回复一行 0。完成全部提交后立即退出。回放文件仅含这些逐轮回答，空轮的 0 不可省略。见[题面答案](examples/sample.out)。
- 判题器先验证可见性、编号、唯一性和启动窗口，随后按计划重建张量与并发事件。越界、冲突、缺失、额外输出等判为 `INVALID score=0`，退出码 1。合法答案退出码 0。算例或工具错误退出码 2。

## P0 复杂度与历史计时

设算子数为 L、边数为 E、请求数为 N、GPU 数为 K，实际交互轮数为 R。基线使用完成时间堆、按大小排序的等待集合和每卡 FIFO。最小等待请求放不下时，其余等待请求也无法放入。空轮无资源变化时不扫描 GPU。每次接纳或失败重试至多检查 K 张卡，仅到达和释放会触发重试。总时间上界为 O(R + E + L log(L+1) + N log(N+1) + (N+L)K)，空间 O(L+E+N+K)。判题器独立按（时刻，卡号）合并事件，不建立 400 万步乘 64 张卡的数组。

平台给出的限制为每例 CPU 1 秒、内存 2 GB。本地 WSL Ubuntu、GCC 15.2、C++17、`-O2` 实测见[原始 CSV](docs/p0_linux.csv)。六个确定性合成用例各跑一次，计时仅覆盖默认参赛进程。CPU 为用户态与内核态时间之和，单位秒，显示精度 0.01 秒。峰值常驻内存单位 KiB。六个用例均通过合法性检查。长链、宽图、2000 请求、稠密图用例均在 1 秒内，峰值常驻内存最大 14080 KiB。两个第 500000 步才有请求的用例耗时 4.22 和 3.49 秒。最后一个请求到达前必须逐轮交互，管道系统调用占主要时间。实际评测平台的计时口径和环境尚未核实，不能保证通过时限。

在 Linux 仓库根目录复测，使用 Ninja 构建和 GNU time。先确保 `build-p0/recheck.csv` 是新的结果路径。

```sh
python3 contest/huawei40/tests/stress.py build-p0/stress
for name in long wide many dense idle late; do
  python3 contest/huawei40/run.py build-p0/hw40_judge build-p0/stress/$name.in /usr/bin/time -f "$name,%U,%S,%e,%M" -ao build-p0/recheck.csv build-p0/hw40_submission
done
```
