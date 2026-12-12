# 实验课 1 · 手算一个菱形 DAG

先打开 [main.cpp](../cpp/src/main.cpp)。`add_task(100, 64)` 的参数依次是计算量（MI）和内存需求（MB）。`add_dependency(a, b, 1000)` 表示 B 依赖 A 的 1000 字节数据。图上括号内是任务 ID。

```text
           B(1)
         ↗      ↘
     A(0)        D(3)
         ↘      ↗
           C(2)
```

从左到右读，四条边是 A→B、A→C、B→D、C→D。先遮住下表，写出各点入度。入度只数前驱条数，不能把字节数相加。

| 刚处理的顶点 | 剩余入度 A B C D | FIFO 队列（左端先出） | 输出前缀 |
| --- | --- | --- | --- |
| 初始 | 0 1 1 2 | A | 空 |
| A | 0 0 0 2 | B C | A |
| B | 0 0 0 1 | C | A B |
| C | 0 0 0 0 | D | A B C |
| D | 0 0 0 0 | 空 | A B C D |

**停在第三行。** B 已经处理，为什么 D 还不能入队？因为 C→D 仍然存在，D 还欠一个前驱。代码里的 `--indegree[edge.to] == 0` 先减一，再判断是否恰好解除最后一条依赖。

## 两个推演

1. 交换 A→B 和 A→C 的添加次序。A 的出边按插入顺序访问，队列变成 C、B，得到 `0 2 1 3`。两种输出都合法，因为 B 和 C 之间没有依赖。它们能否同时运行，还得看处理器和输入数据。
2. 再假设加一条 D→B。A、C 可依次移除，随后 B 还等 D，D 还等 B。队列空了但只输出两个任务。此时 `is_acyclic()` 返回 `false`，`topological_order()` 抛出 `std::runtime_error`，消息为 `dependency cycle detected: no complete topological order`。

**自测**　把 A→B 的 1000 改成 0，B 能在 A 之前出现吗？不能。数据量影响未来的传输耗时，依赖边仍然存在。可查看 [zero_cost 测试](../cpp/tests/test_dag.cpp)。

# 实验课 2 · 同一对主机为什么会走不同的路？

[basic_cluster](basic_cluster/) 提供另一组菱形任务和合成集群参数。先按[字段说明](../docs/data_schema.md)区分任务编号、处理器编号和网络节点编号。假设把任务 0 放在处理器 0，2048 MB 小于容量 65536 MB，计算时间为 12000 / 10000 = 1.2 s。处理器 0、1 分别连接网络节点 0、3。

假设输出需要从节点 0 送到 3，令 D 为字节数。两条路径各经过两跳，逐跳存储转发意味着每一跳都要计入整份数据的发送时间。

| 路径 | 总时间公式（秒） | D = 1024 | D = 104857600 |
| --- | --- | ---: | ---: |
| 0 → 1 → 3 | 2 × (0.001 + D / 1000000) | **0.004048** | 209.7172 |
| 0 → 2 → 3 | 2 × (0.01 + D / 100000000) | 0.02002048 | **2.117152** |

**复试练习**　令两式相等，得到约 9090.91 bytes。小于这个值时，低时延路径更快。大于这个值时，带宽优势抵消了额外时延。试着解释为什么只按跳数无法决定选哪条路径。

测试直接构造相同的网络，修改 CSV 不会改变程序结果。两次查询互相独立，未模拟排队。

## 在 Windows 上验证

在 VS 2022 的 x64 Native Tools 命令提示符中进入仓库根目录。以下两种方式任选其一，分别使用独立构建目录。CTest 执行全部测试，最后一条命令单独显示网络测试的两行输出。

### Ninja 等单配置生成器

配置时选定 Release。可执行文件直接位于构建目录。

```bat
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_TRY_COMPILE_CONFIGURATION=Release
cmake --build build
ctest --test-dir build --output-on-failure
.\build\hcds_network_tests.exe
```

### Visual Studio 2022 多配置生成器

构建和测试时分别指定 Release。可执行文件位于 Release 子目录。

```bat
cmake -S . -B build-vs -G "Visual Studio 17 2022" -A x64
cmake --build build-vs --config Release
ctest --test-dir build-vs -C Release --output-on-failure
.\build-vs\Release\hcds_network_tests.exe
```
