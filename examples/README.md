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
