# HCDS · 异构集群 DAG 调度

**研究问题**　在计算能力与链路带宽不同的集群中，考虑网络拓扑和链路等待时间，能否缩短整个工作流的完成时间？

**Step 1 已实现**　用 C++17 构造任务依赖图、检查输入、检测环并生成拓扑序。当前程序只回答“哪些任务必须在另一些任务之前”。处理器放置、通信时间、调度算法与实验均在规划中。项目面向复试和可复现的模拟研究，不提供真实集群测量。

## 先跑一次

需要 CMake 3.16+、支持 C++17 的编译器及相应构建工具。核心仅依赖标准库。以下命令从项目根目录运行，顶层 `CMakeLists.txt` 在这里。

### 本机 Windows · MSVC + Ninja

在 PowerShell 中执行。第一条命令在子进程内载入本机 VS 2022 Preview 环境，完成配置、编译和测试，无需改系统 PATH。

```powershell
cmd.exe /d /c 'call "C:\Program Files\Microsoft Visual Studio\2022\Preview\VC\Auxiliary\Build\vcvars64.bat" && cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_TRY_COMPILE_CONFIGURATION=Release && cmake --build build --config Release && ctest --test-dir build -C Release --output-on-failure'
.\build\hcds_tests.exe
.\build\hcds.exe
```

本机用 CMake 3.30.5 验证。默认试编译写入调试数据库时曾报 MSVC C1902，因此上面同时指定试编译与项目构建为 Release。已打开 x64 Native Tools 命令提示符时，可以直接分步执行下面的命令。

### 通用分步命令

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_TRY_COMPILE_CONFIGURATION=Release
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
```

Linux/macOS 下运行 `./build/hcds`。使用 Visual Studio 多配置生成器时，配置改用 `cmake -S . -B build-vs`，构建与测试也用 `build-vs`，运行 `.\build-vs\Release\hcds.exe`。不同生成器使用不同构建目录。CMake 3.16–3.19 可在构建目录内执行 `ctest -C Release --output-on-failure`。

预期 CTest 的 `dag` 单元测试和 `diamond_demo` 运行检查均通过。示例输出如下。

```text
Topological order: 0 1 2 3
```

试着交换 1 和 2。为什么顺序依然合法？先看[菱形图手算](examples/README.md)，再对照 [Kahn 算法](cpp/src/dag.cpp)。

## 目录与阅读顺序

| 位置 | 阅读目标 |
| --- | --- |
| [cpp/src/main.cpp](cpp/src/main.cpp) | 看四个任务和四条依赖怎样构成一次分叉和汇合 |
| [cpp/include/hcds](cpp/include/hcds) | 理解 Task、Edge 和 Dag 的接口 |
| [cpp/src/dag.cpp](cpp/src/dag.cpp) | 跟踪入度和队列的变化，解释环检测 |
| [cpp/tests/test_dag.cpp](cpp/tests/test_dag.cpp) | 学会验证所有合法拓扑序都满足的性质 |
| [examples](examples/README.md) | 手算、边界情形与练习 |
| [docs](docs/408_mapping.md) | 408 复盘、[研究问题](docs/research_problem.md)、[系统模型](docs/system_model.md)、[算法计划](docs/algorithm_plan.md)、[实验计划](docs/experiment_plan.md) |

## API 约定

- `add_task(workload_mi, memory_demand_mb)` 返回从 0 连续分配的 ID。只读访问 `tasks()[i]` 和 `adjacency()[i]` 分别得到任务和它的出边列表。跨插入操作请保留 ID，容器扩容可能使元素引用失效。
- `add_dependency(from, to, data_size_bytes)` 检查两个端点，越界抛 `std::out_of_range`。自环和同向重复边抛 `std::invalid_argument`，修改数据量也不能重复添加。三个数值字段都必须有限且非负，违规抛 `std::invalid_argument`。
- 多节点环在整图检查时识别。`is_acyclic()` 返回布尔值，`topological_order()` 遇环抛 `std::runtime_error`。只需要拓扑序时直接调用后者即可，避免重复遍历。空图无环且顺序为空。
