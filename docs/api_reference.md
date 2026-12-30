# HCDS 接口速查

写调度器、测试或示例时先查本文件。模型假设见[系统模型](system_model.md)，算法规则见[算法计划](algorithm_plan.md)。公开头文件都在 `cpp/include/hcds/`，命名空间为 `hcds`。时间单位是秒（s），数据量是字节（bytes），带宽是 bytes/s，计算量是 MI，计算能力是 MI/s，内存是十进制 MB（1 MB = 1,000,000 bytes）。

本页列出当前工作区已实现的接口。HEFT 和 CPOP 的入口分别在 `hcds/heft_scheduler.h` 和 `hcds/cpop_scheduler.h`。拓扑无排队对照与 Full TCA-HEFT 共用 `hcds/tca_heft_scheduler.h`。Step 4.5 提供[只读诊断](../cpp/include/hcds/schedule_diagnostics.h)。当前没有 CSV 加载器。

## 1. 模块怎么串起来

```text
Dag + ProcessorSet + NetworkTopology
        │
        ├─ 规划：average_* / StaticCommunicationCosts
        │         HEFT 和两种拓扑对照使用 compute_upward_ranks → order_by_upward_ranks
        │         CPOP 计算双向秩，选择一条关键路径并维护就绪堆
        │         IntervalCalendar（每台处理器一份）
        │
        ├─ 静态放置：FcfsScheduler::schedule → SimulationPlan
        │         HeftScheduler::schedule → HeftResult（含 SimulationPlan）
        │         CpopScheduler::schedule → CpopResult（含 SimulationPlan）
        │         TopologyNoQueueScheduler / FullTcaHeftScheduler → TcaHeftResult
        │
        └─ 评价：Simulator::run(dag, processors, net, plan)
                  StrictFcfsScheduler::run(dag, processors, net)
                  → SimulationResult
```

静态 FCFS 产出映射，HEFT、CPOP 与两种拓扑对照还提供每台处理器的执行顺序。固定计划只约束计算放置和可选的槽序。模拟器根据生产者完成或上一跳到达事件申请链路。严格运行时 FCFS 自己跑完整在线过程，直接返回运行记录。

## 2. 公共类型与编号

| 类型 | 头文件 | 含义 |
| --- | --- | --- |
| `TaskId` | `hcds/task.h` | `std::size_t`，由 `Dag::add_task` 从 0 连续分配 |
| `ProcessorId` | `hcds/processor_set.h` | `std::size_t`，由 `ProcessorSet::add_processor` 从 0 连续分配 |
| `NetworkNodeId` / `LinkId` | `hcds/network_topology.h` | `std::size_t`，分别由 `add_node` / `add_link` 从 0 连续分配 |
| `Task` | `hcds/task.h` | `id`、`workload_mi`、`memory_demand_mb` |
| `Edge` | `hcds/dag.h` | 出边：`to` 是后继任务，`data_size_bytes` 是传输量。源任务由邻接表行号给出 |
| `Processor` | `hcds/processor_set.h` | `id`、`compute_speed_mi_per_s`、`memory_capacity_mb`、`network_node_id` |
| `NetworkNode` | `hcds/network_topology.h` | `id`、`label` |
| `NetworkLink` | `hcds/network_topology.h` | `id`、`from`、`to`、`bandwidth_bytes_per_s`、`latency_s` |
| `Route` | `hcds/network_topology.h` | `nodes`、`links`、`estimated_time_s`（静态路径时间，不含排队） |
| `SimulationPlan` | `hcds/simulation_types.h` | `processor_for_task[task]` 给出映射，可选的 `execution_order[p]` 给出槽内执行顺序 |
| `SimulationResult` | `hcds/simulation_types.h` | 任务记录、传输记录和四项汇总指标 |

跨 `add_*` 调用请保存返回的 ID。`tasks()`、`adjacency()` 返回的是内部容器引用，后续插入可能使元素引用失效。

## 3. 任务 DAG · `hcds/dag.h`

用途：构图、查依赖、做拓扑排序和环检测。

| 接口 | 作用 | 失败时 |
| --- | --- | --- |
| `TaskId add_task(workload_mi, memory_demand_mb)` | 追加任务并返回新 ID | 数值非有限或为负：`invalid_argument` |
| `void add_dependency(from, to, data_size_bytes)` | 添加 `from → to` 及传输量 | 端点越界：`out_of_range`；自环、重复边、非法数据量：`invalid_argument` |
| `const std::vector<Task>& tasks() const` | 按下标 `TaskId` 取任务 | 无 |
| `const std::vector<std::vector<Edge>>& adjacency() const` | `adjacency()[i]` 是任务 i 的出边 | 无 |
| `std::vector<TaskId> topological_order() const` | Kahn 拓扑序。入口按 TaskId 入队，后继按出边添加顺序入队 | 有环：`runtime_error` |
| `bool is_acyclic() const` | 只判断是否无环 | 无 |

常用写法：

```cpp
hcds::Dag dag;
const auto a = dag.add_task(100, 64);
const auto b = dag.add_task(200, 128);
dag.add_dependency(a, b, 1000);

const hcds::Task& task = dag.tasks()[a];
for (const hcds::Edge& edge : dag.adjacency()[a]) {
    // edge.to 是后继，edge.data_size_bytes 是这条边的数据量
}

// 邻接表只给出边。需要前驱时自行反转：
std::vector<std::vector<hcds::TaskId>> predecessors(dag.tasks().size());
for (hcds::TaskId from = 0; from < dag.tasks().size(); ++from) {
    for (const auto& edge : dag.adjacency()[from]) {
        predecessors[edge.to].push_back(from);
    }
}
```

零字节依赖仍保留先后约束。多节点环在 `topological_order()` / `is_acyclic()` 时检查。只需要拓扑序时直接调用 `topological_order()`。空图无环，顺序为空。当前任务没有释放时间字段，模拟从 0 s 开始。

## 4. 处理器 · `hcds/processor_set.h`

用途：登记异构计算节点，检查内存，计算理论执行时间。

| 接口 | 作用 | 失败时 |
| --- | --- | --- |
| `ProcessorId add_processor(speed, capacity, network_node_id)` | 追加处理器并返回新 ID | 速度非有限或不大于 0、容量非有限或为负：`invalid_argument` |
| `const Processor& get_processor(id) const` | 按下标取处理器 | ID 越界：`out_of_range` |
| `std::size_t size() const` | 处理器台数 | 无 |
| `bool contains(id) const` | `id < size()` | 无 |
| `bool is_memory_feasible(id, memory_demand_mb) const` | `demand <= capacity` 为可行，刚好等于容量也算可行 | ID 越界：`out_of_range`；需求非法：`invalid_argument` |
| `double execution_time(task, id) const` | `w(i,p) = workload_mi / compute_speed_mi_per_s` | 超内存：`domain_error`；工作量非法：`invalid_argument`；结果溢出：`overflow_error` |
| `validate_processor_network_mapping(processors, topology)` | 检查每台处理器的 `network_node_id` 是否存在 | 缺失端点：`out_of_range` |

```cpp
hcds::ProcessorSet processors;
const auto p0 = processors.add_processor(10, 200, node0);
const double w = processors.execution_time(dag.tasks()[0], p0);
if (!processors.is_memory_feasible(p0, dag.tasks()[1].memory_demand_mb)) {
    // 该任务不能放到 p0
}
```

处理器 ID 与网络节点 ID 相互独立。多台处理器可以共享同一个网络端点。添加处理器时不检查端点是否存在，首次模拟或严格 FCFS 前再调用 `validate_processor_network_mapping`。

## 5. 网络拓扑 · `hcds/network_topology.h`

在有向网络中按消息大小求静态最短时间路径。两种拓扑对照、模拟器和严格 FCFS 使用此接口。HEFT 和 CPOP 在规划时使用单独的静态通信参数。

| 接口 | 作用 | 失败时 |
| --- | --- | --- |
| `NetworkNodeId add_node(label)` | 追加节点。`label` 不能为空，允许重复 | 空标签：`invalid_argument` |
| `LinkId add_link(from, to, bandwidth, latency)` | 追加一条有向链路。允许同向平行链路 | 端点未知：`out_of_range`；自环、带宽非正、时延非法：`invalid_argument` |
| `get_node(id)` / `get_link(id)` | 按下标取值 | 越界：`out_of_range` |
| `has_node` / `has_link` / `node_count` / `link_count` | 查询规模 | 无 |
| `link.service_time_s(bytes)` | `latency_s + bytes / bandwidth_bytes_per_s` | 数据量非法：`invalid_argument`；溢出：`overflow_error` |
| `std::optional<Route> find_route(src, dst, bytes)` | Dijkstra 最短静态时间路径 | 端点未知：`out_of_range`；`bytes` 非有限或不大于 0：`invalid_argument`；路径时间溢出：`overflow_error`；不可达返回 `std::nullopt` |

```cpp
hcds::NetworkTopology net;
const auto n0 = net.add_node("cpu0");
const auto n1 = net.add_node("cpu1");
net.add_link(n0, n1, 50, 0.5);  // 50 bytes/s，时延 0.5 s
if (auto route = net.find_route(n0, n1, 100)) {
    // route->links 是逐跳 LinkId，route->estimated_time_s 不含排队
}
```

同一端点之间的正数据量路径是单节点、空链路、0 秒。双向连通需要显式加两个方向。`find_route` 不接受 0 字节；零字节依赖在模拟里跳过路由。

## 6. 规划成本 · `hcds/scheduling_cost.h`

HEFT 与 CPOP 计算秩时用平均成本，放置时用指定处理器对的静态通信成本。两种拓扑对照仅在排序时使用平均成本。评价仍以模拟器为准。

| 接口 | 作用 | 失败时 |
| --- | --- | --- |
| `average_computation_cost(task, processors)` | 只对内存可行处理器等权平均 `w(i,p)` | 没有可行处理器（含空集合）：`domain_error` |
| `average_communication_cost(bytes, avg_bw, avg_startup)` | `bytes / avg_bw + avg_startup`；零字节返回 0 | 参数非法：`invalid_argument`；溢出：`overflow_error` |
| `StaticCommunicationCosts(B, L)` | `B[from][to]` 为有向带宽，`L[from]` 为发送端启动时间。P ≥ 1，矩阵必须是 P×P | 维度或数值非法：`invalid_argument` |
| `processor_count()` | 等于 `L.size()` | 无 |
| `average_cost(bytes)` | 排序用。跨处理器带宽取算术平均，启动时间取算术平均。仅 1 台处理器时返回 0 | 数据量非法：`invalid_argument` |
| `cost(from, to, bytes)` | 放置用。同处理器或零字节返回 0；否则 `L[from] + bytes / B[from][to]` | ID 越界：`out_of_range`；数据量非法：`invalid_argument` |

```cpp
const hcds::StaticCommunicationCosts comm(
    {{0, 10, 20}, {30, 0, 10}, {20, 30, 0}},
    {0.25, 0.5, 0.75});
comm.average_cost(120);     // 6.5 s，供向上秩使用
comm.cost(0, 1, 120);       // 12.25 s，供放置使用
comm.cost(1, 0, 120);       // 4.5 s
comm.cost(2, 2, 120);       // 0，同处理器
```

`B` 和 `L` 的下标必须与 `ProcessorSet` 的 `ProcessorId` 一致。对角线被忽略。`cost` 不检查网络是否可达。

## 7. 向上秩与排序 · `hcds/task_rank.h`

用途：实现经典 HEFT 的任务优先级。

| 接口 | 作用 | 失败时 |
| --- | --- | --- |
| `compute_upward_ranks(dag, processors, comm)` | 逆拓扑序计算 `rank_u(i) = avg_w(i) + max(avg_c(i,j) + rank_u(j))`。返回值按下标 `TaskId` | 通信矩阵规模不符：`invalid_argument`；有环：`runtime_error`；无可行处理器：`domain_error`；加法溢出：`overflow_error` |
| `order_by_upward_ranks(dag, ranks)` | 按秩降序稳定排序。同秩保留拓扑序 | 长度不符、秩非法、后继秩高于前驱：`invalid_argument`；有环：`runtime_error` |

```cpp
const auto ranks = hcds::compute_upward_ranks(dag, processors, comm);
const auto order = hcds::order_by_upward_ranks(dag, ranks);
for (hcds::TaskId task_id : order) {
    // 按 HEFT 顺序逐个放置
}
```

菱形图手算：出口秩 8，两个中间任务 31 和 28，入口 43，处理顺序 `0 1 2 3`。出口任务没有后继，最大后继项取 0。

## 8. 计算槽日历 · `hcds/interval_calendar.h`

HEFT、CPOP 与两种拓扑对照用日历做插入式放置。每台处理器准备一份日历。查询不改日历，选定后再 `insert`。

| 接口 | 作用 | 失败时 |
| --- | --- | --- |
| `find_earliest(ready, duration)` | 返回最早区间 `[start, finish)`，满足 `start >= ready`、槽空闲、空隙足够。零时长也要等槽空闲。首尾相接合法 | 时间非法：`invalid_argument`；结束时刻溢出或正时长无法推进时钟：`overflow_error` |
| `insert(start, finish)` | 写入左闭右开区间。`start == finish` 时忽略 | 时间非法、`start > finish`、与已有区间重叠：`invalid_argument` |
| `latest_start_upper(deadline, duration)` | 只读。返回最晚计算起点的乐观上界，无可容纳空隙返回 `nullopt` | 时间非法或时长为 0 抛 `invalid_argument` |
| `free_time_upper(start, end)` | 只读。返回半开窗口内空闲秒数的上界 | 时间非法或窗口反向抛 `invalid_argument` |

```cpp
hcds::IntervalCalendar calendar;
calendar.insert(0, 2);
calendar.insert(6, 9);
calendar.insert(12, 15);

auto [est, eft] = calendar.find_earliest(3, 3);  // [3, 6)
auto later = calendar.find_earliest(3, 4);       // [15, 19)
calendar.insert(est, eft);
```

规划日历与模拟器的链路预约表相互独立。HEFT、CPOP 与两种拓扑对照根据插空后的计划起止时间导出槽内执行顺序。

## 9. 静态 FCFS · `hcds/fcfs_scheduler.h`

用途：通信无感知的放置基线。只返回映射。

| 接口 | 作用 | 失败时 |
| --- | --- | --- |
| `FcfsScheduler::schedule(dag, processors)` | 在前驱已分配的任务中按（预计可分配时间，TaskId）取最小者；优先 ID 最小的空闲可行处理器，否则选最早空闲者 | 无内存可行处理器：`domain_error`；有环：`runtime_error` |

```cpp
const auto plan = hcds::FcfsScheduler{}.schedule(dag, processors);
const auto result = hcds::Simulator{}.run(dag, processors, net, plan);
```

规划忽略通信，因此后分配的任务仍可能在模拟中先启动。

## 10. 严格运行时 FCFS · `hcds/fcfs_scheduler.h`

用途：在线对照。全局队首等待计算槽或输入时，其他任务都不能启动。

| 接口 | 作用 | 失败时 |
| --- | --- | --- |
| `StrictFcfsScheduler::run(dag, processors, topology)` | 直接返回 `SimulationResult` | 有环：`runtime_error`；端点缺失：`out_of_range`；没有内存可行且输入可达的处理器：`domain_error` |

```cpp
const auto strict = hcds::StrictFcfsScheduler{}.run(dag, processors, net);
```

只重放它的处理器映射会丢掉队首阻塞，不能再用 `Simulator` 还原同一条时间线。

## 11. 固定映射模拟器 · `hcds/simulator.h`

用途：在给定映射下做确定性离散事件模拟，评价 makespan。

`execution_order` 外层为空时，按（实际就绪时间，任务 ID）派发。否则每个处理器一行，包含所有映射到该处理器的任务各一次，未使用的处理器对应空行。队首未就绪时仅本槽等待。顺序无效或与依赖共同成环会抛 `std::invalid_argument`。

| 接口 | 作用 | 失败时 |
| --- | --- | --- |
| `Simulator::run(dag, processors, topology, plan)` | 按映射执行计算、逐跳传输和链路竞争 | 计划长度不符：`invalid_argument`；未知处理器或缺失网络端点：`out_of_range`；有环：`runtime_error`；映射后超内存：`domain_error`；跨处理器正字节依赖不可达：`domain_error` |

```cpp
hcds::SimulationPlan plan;
plan.processor_for_task = {0, 0, 1};
const auto result = hcds::Simulator{}.run(dag, processors, net, plan);
```

模拟器不选择处理器，不动态改路。同处理器或零字节依赖在前驱完成后立即交付。跨处理器正字节依赖按静态最短时间路径逐跳预约。

## 12. 模拟结果 · `hcds/simulation_types.h`

| 字段 | 含义 |
| --- | --- |
| `result.tasks[task_id]` | `TaskRecord`：处理器、执行时间、状态、就绪 / 开始 / 结束时刻 |
| `result.transfers` | 跨处理器正字节传输。含路径、逐跳区间和等待时间 |
| `makespan_s` | 全部任务完成时刻的最大值 |
| `total_computation_time_s` | 各任务实际计算时长之和 |
| `total_communication_service_time_s` | 各跳服务时间之和 |
| `total_link_wait_time_s` | 各跳等待时间之和 |

`TaskState` 取值为 `Waiting`、`Ready`、`Running`、`Completed`。正常返回时所有任务都是 `Completed`。`HopRecord` 含 `link_id`、`start_time_s`、`finish_time_s`、`waiting_time_s` 和可选的同刻请求轮次 `request_round`。`TransferRecord::dependency_order` 是源任务出边列表中的下标。

核对[逐跳时间线](algorithm_plan.md#step-45-通信顺序与汇合等待诊断)时，跳下标取自 `TransferRecord::hops` 的位置。固定映射重放中，首跳可申请时刻取生产者的实际完成时刻，后续取上一跳结束时刻。当前结果不含规划预约、提交次序或同刻事件轮号。`transfers` 的排列顺序不能用来判定链路服务先后。

```cpp
const auto& rec = result.tasks[task_id];
// rec.processor_id, rec.ready_time_s, rec.start_time_s, rec.finish_time_s
```

## 13. 模拟器内部积木

写新调度器时通常不必直接调用。改事件引擎或链路模型时再用。

| 接口 | 头文件 | 作用 |
| --- | --- | --- |
| `EventQueue::push / empty / next_time / pop` | `hcds/event_queue.h` | 按（事件时间，入队序号）取出完成事件。空队列取队首：`out_of_range` |
| `ComputeComplete` / `HopComplete` | `hcds/event_queue.h` | 计算完成或某一跳完成 |
| `LinkReservationTable(link_count)` | `hcds/link_reservation_table.h` | 每条链路一份预约日历 |
| `reserve(link, earliest, service)` | 同上 | 在 `earliest` 之后预约最早空隙，返回 `HopRecord`。零时长不占链路 |

`cpp/src/simulation_runtime.h`、`communication_engine.h`、`simulation_time.h` 位于 `cpp/src/`，只给模拟实现使用。

## 14. HEFT · `hcds/heft_scheduler.h`

用途：经典 HEFT 静态放置。按向上秩处理任务，对每台内存可行处理器计算数据就绪下界和插空 EST/EFT，选择 EFT 最小者；EFT 相同则保留较小处理器 ID。只返回规划结果。

| 接口 | 作用 | 失败时 |
| --- | --- | --- |
| `HeftScheduler::schedule(dag, processors, communication)` | 返回映射、槽内执行顺序、向上秩、放置顺序、规划起止时间和 `predicted_makespan` | 通信矩阵规模不符：`invalid_argument`；有环：`runtime_error`；无内存可行处理器：`domain_error`；时间或秩溢出：`overflow_error` |

```cpp
const auto planned = hcds::HeftScheduler{}.schedule(dag, processors, comm);
const auto result = hcds::Simulator{}.run(
    dag, processors, net, planned.plan);
```

`predicted_makespan` 是规划完成时间。评价以 `Simulator` 的 `makespan_s` 为准。`scheduling_order` 为放置顺序，`plan.execution_order` 为插空后的执行顺序。模拟器不锁定规划起点。

**仅传映射的对照。** 下方手写放置示意省略了槽序导出，最后一行传入的计划只固定处理器。要复现 HEFT 主结果，请使用上方的 `planned.plan`。[同一映射的手算例](algorithm_plan.md#heft-放置与模拟回放的两个手算用例)中，保留槽序的工期为 9 s，仅传映射为 11 s。

```cpp
#include "hcds/dag.h"
#include "hcds/interval_calendar.h"
#include "hcds/processor_set.h"
#include "hcds/scheduling_cost.h"
#include "hcds/simulator.h"
#include "hcds/task_rank.h"

const auto ranks = hcds::compute_upward_ranks(dag, processors, comm);
const auto order = hcds::order_by_upward_ranks(dag, ranks);

std::vector<hcds::IntervalCalendar> calendars(processors.size());
std::vector<hcds::ProcessorId> processor_for_task(dag.tasks().size());
std::vector<double> finish_times(dag.tasks().size(), 0.0);

for (hcds::TaskId task_id : order) {
    // 1. 对每个内存可行处理器 candidate：
    //    ready = max(前驱 finish_times[pred] + comm.cost(pred_p, candidate, bytes))
    //    [est, eft] = calendars[candidate].find_earliest(ready, execution_time)
    // 2. 选 EFT 最小的处理器；EFT 相同则保留较小处理器 ID
    // 3. calendars[chosen].insert(est, eft)
    // 4. processor_for_task[task_id] = chosen; finish_times[task_id] = eft;
}

const auto result = hcds::Simulator{}.run(
    dag, processors, net, {processor_for_task});
```

前驱列表需要自己从 `adjacency()` 反转，因为 `Dag` 只保存出边。放置阶段用 `comm.cost`，排序阶段用 `comm.average_cost`。最终 makespan 以 `Simulator` 的结果为准。

## 15. 经典 CPOP

使用 [`hcds/cpop_scheduler.h`](../cpp/include/hcds/cpop_scheduler.h)。已有任务图、处理器、静态通信参数和模拟拓扑时，按下例保留规划与重放两份结果。

```cpp
#include "hcds/cpop_scheduler.h"
#include "hcds/simulator.h"

const auto planned = hcds::CpopScheduler{}.schedule(dag, processors, comm);
const auto replay = hcds::Simulator{}.run(dag, processors, net, planned.plan);
```

| `CpopResult` 字段 | 含义 |
|---|---|
| `upward_ranks`、`downward_ranks`、`priorities` | 按任务 ID 索引的向上秩、向下秩与二者之和 |
| `critical_path`、`critical_processor` | 选中路径的有序任务 ID 和 `std::optional<ProcessorId>`。空图对应空路径和 `std::nullopt` |
| `scheduling_order`、`plan` | 从就绪堆取出的放置顺序，以及含映射和插空后槽序的 `SimulationPlan` |
| `start_times`、`finish_times`、`predicted_makespan` | 按任务 ID 索引的预计起止时间和预计工期。重放工期见 `replay.makespan_s` |

`CpopScheduler{}.schedule_with_costs(dag, W, comm)` 接受 `std::vector<std::vector<double>>`，每个任务一行，每个处理器一列。W 的非负有限耗时取代工作量、速度与内存筛选，只用于[静态算例](algorithm_plan.md#论文算例与手算验收)。两个入口使用同一套选路与放置逻辑。

维度或矩阵元素非法抛出 `std::invalid_argument`，有环抛出 `std::runtime_error`，没有可行处理器抛出 `std::domain_error`，时间或秩溢出抛出 `std::overflow_error`。完整例子见 [test_cpop.cpp](../cpp/tests/test_cpop.cpp)。

## 16. 两种拓扑对照

[`hcds/tca_heft_scheduler.h`](../cpp/include/hcds/tca_heft_scheduler.h) 提供两个无状态的 C++17 入口。传入相同的 DAG、处理器、拓扑和静态秩成本。每次重放只传对应的 `plan`。

```cpp
#include "hcds/tca_heft_scheduler.h"
#include "hcds/simulator.h"

const auto control = hcds::TopologyNoQueueScheduler{}.schedule(dag, ps, net, costs);
const auto full = hcds::FullTcaHeftScheduler{}.schedule(dag, ps, net, costs);
const auto control_run = hcds::Simulator{}.run(dag, ps, net, control.plan);
const auto full_run = hcds::Simulator{}.run(dag, ps, net, full.plan);
```

| `TcaHeftResult` 字段 | 含义 |
|---|---|
| `upward_ranks`、`scheduling_order` | 按任务 ID 存储的向上秩及按秩放置的任务序列 |
| `trials[i]` | 按处理器 ID 升序记录所有可行候选的 `ProcessorTrial`。包含 `processor_id`、`data_ready_time_s`、`start_time_s`、`finish_time_s`。不可行位置跳过，行内下标不一定等于处理器 ID |
| `data_ready_times`、`start_times`、`finish_times` | 按任务 ID 存储的获选位置的预计输入到齐、开始与完成时间，单位为秒 |
| `predicted_makespan`、`plan` | 最大预计完成时刻（空图为 0）与包含映射、最终槽序的模拟计划 |
| `reservations` | 仅 Full 保存获选跨处理器正字节输入的 `TransferRecord`。按任务放置、前驱、路径顺序展开 `hops` 即预约提交次序。共享端点保留零跳记录。无排队组为空 |

无内存可行位置或所有可行位置都存在不可达输入时，抛出带任务 ID 和原因的 `std::domain_error`。不存在的网络端点、静态矩阵规模不符、有环与时间溢出均按下表报错。详见[运行示例](../examples/tca_heft_demo.cpp)和[输出格式](data_schema.md#step-44-计划与重放输出)。

### Step 4.5 只读诊断

```cpp
#include "hcds/schedule_diagnostics.h"
#include "hcds/simulator.h"

auto full = hcds::FullTcaHeftScheduler{}.schedule(dag, ps, net, costs);
auto replay = hcds::Simulator{}.run(dag, ps, net, full.plan);
auto comparison = hcds::diagnose_full(dag, ps, net, full, replay);
auto after = hcds::Simulator{}.run(dag, ps, net, moved_plan);
auto moved = hcds::diagnose_replay(dag, ps, net, moved_plan, after);
```

两个入口均接收常量引用，要求同输入和对应的完整槽序。前者只用于原 Full，后者用于没有链路预约的固定计划。只传映射的派发对照须先从实际记录取得执行次序，不能套用旧槽序。对齐依据为源、目标、出边下标、跳下标和链路 ID。缺失、重复、轮次缺失、路径或时刻冲突会报错。诊断不重新求路，也不重新运行调度器。

返回 `ScheduleDiagnostics`。每条依赖有一个 `inputs` 项，每个实际网络跳有一个 `hops` 项。仅比较模式填充计划时刻、提交下标和 `reversals`。每条发生反转的链路至多一项，两个下标指向 `hops` 中首对交换的记录。重放模式的空反转列表表示无计划可比。任务、输入和跳分别用 `tasks_on_finish_chain` 或 `on_finish_chain` 标记约束回溯。注意某条通信能阻塞别的传输，即使它没有推迟自身接收任务。详见[结果](step45_results.md)和[字段](data_schema.md#step-45-诊断输出)。

### Step 5.1 竞争任务改放

```cpp
#include "hcds/joint_placement.h"
#include "hcds/simulator.h"

auto run = hcds::JointPlacementScheduler{}.schedule(dag, ps, net, costs);
auto result = hcds::Simulator{}.run(dag, ps, net, run.schedule.plan);
```

[入口](../cpp/include/hcds/joint_placement.h)的第五个参数 `PlacementRule` 默认为 `Joint`。可选 `XOnly`、`JoinOnly`、`PlannedOrder`、`IgnoreSlots`。使用 `Disabled` 直接返回原 Full 的计划和空决策列表。其余模式下 `decisions` 按放置顺序逐项记录任务、默认位置、原因和局部试算次数。只有两案可比时才有 `comparison`。其中 `keep` 与 `local` 都含原试排行、规划、修正、忽略槽等待的完成时刻及实际比较值。获选位置从 `schedule.plan.processor_for_task` 读取。未选位置及修正时间均不写入正式日历。

`local_placement_control(dag, ps, net, costs, task)` 是独立诊断入口，固定 Full 的前缀，强制一次本地放置，剩余任务继续用 Full。指定任务没有可比两案时抛 `std::invalid_argument`，任务越界时抛 `std::out_of_range`。它不接收模拟记录，常规策略也不调用它。参见[消融实验](step51_results.md)。

### Step 5.2 多级安全剪枝

```cpp
#include "hcds/sp_tca_heft_scheduler.h"
#include "hcds/simulator.h"

// dag、ps、net、costs 与 Full 入口相同
auto sp = hcds::SpTcaHeftScheduler{}.schedule(
    dag, ps, net, costs, hcds::PruningLevel::SlotDeadline, true);
auto replay = hcds::Simulator{}.run(dag, ps, net, sp.schedule.plan);
```

- `PruningLevel` 按 Disabled、Ordered、NoQueue、Capacity、SlotDeadline 递增。Disabled 直接返回原 Full 和全量计数，不生成审计行。Ordered 仅预处理和排序。NoQueue 指无排队下界，保留者照常预约链路。默认启用完整三级剪枝、关闭审计。
- `SpTcaHeftResult.schedule` 沿用 TcaHeftResult，只有 `trials` 缩减到实际试排的位置，仍按处理器 ID 排列。被跳过者没有模拟的 EFT。计数见 `counts`，其中 `feasible = evaluated + by_lower_bound + by_capacity + by_slot`，两类 fallback 均计入 evaluated。
- 设 `record_audit=true` 后，`audit` 按访问次序保存任务、处理器、下界、当时的 U 与处理结果。每步首次 U 为空。仅容量和计算空隙剪枝附带 `CapacityProof`，包含链路、启动截止上界、窗口、需求下界与容量上界。它们只用于解释筛选。参见[分级复现](step52_results.md)。

### Step 6 消融与同前缀观测

- `full_topological_control(dag, ps, net, costs)` 返回 TcaHeftResult，只改变任务顺序。`JointPlacementScheduler` 另可传 `PlacementRule::SharedOnly`，放宽触发筛选，沿用真实完整试排和原提交规则。
- `inspect_full_prefixes(dag, ps, net, costs, rule)` 返回 JointPlacementResult。`decisions` 为规则在每个 Full 前缀上的建议，`schedule` 始终为原 Full 的提交结果。传 Disabled 抛 `std::invalid_argument`。各规则从头运行的结果直接调用调度器取得。
- [实验入口与冻结检查](../examples/README.md#step-6-留出实验)使用独立输出目录。静态策略和严格运行时 FCFS 的计时口径见[实验协议](step6_protocol.md)。

## 17. 异常约定

| 异常 | 常见原因 |
| --- | --- |
| `std::invalid_argument` | 非有限值、负数、非正速度或带宽、自环、重复边、秩或计划长度不符、日历重叠 |
| `std::out_of_range` | 任务、处理器、网络节点或链路 ID 越界；处理器引用了不存在的网络端点 |
| `std::domain_error` | 任务超过处理器内存；没有可行处理器；映射后的传输不可达 |
| `std::runtime_error` | 依赖成环；模拟死锁 |
| `std::overflow_error` | 执行时间、通信成本、秩、路径时间或日历结束时刻超出有限 `double` |

非法输入会立即抛错。调用方应捕获 `std::exception` 并报告 `what()`。

## 18. 头文件一览

| 头文件 | 主要内容 |
| --- | --- |
| `hcds/task.h` | `TaskId`、`Task` |
| `hcds/dag.h` | `Edge`、`Dag` |
| `hcds/processor_set.h` | `Processor`、`ProcessorSet`、映射校验 |
| `hcds/network_topology.h` | 网络节点、链路、路径、`NetworkTopology` |
| `hcds/scheduling_cost.h` | 平均成本、`StaticCommunicationCosts` |
| `hcds/task_rank.h` | 向上秩、按秩排序 |
| `hcds/interval_calendar.h` | 计算槽插空日历 |
| `hcds/heft_scheduler.h` | 经典 HEFT 放置 |
| `hcds/cpop_scheduler.h` | 经典 CPOP 规划及原论文矩阵入口 |
| `hcds/tca_heft_scheduler.h` | 拓扑无排队对照、Full TCA-HEFT、逐位置试排和计划预约 |
| `hcds/schedule_diagnostics.h` | 固定槽序逐跳对齐、输入等待、链路首对反转和终点回溯 |
| `hcds/joint_placement.h` | X 改放、五种消融、关闭机制与单步改放对照 |
| `hcds/placement_controls.h` | 稳定拓扑序对照与只读 Full 前缀观测 |
| `hcds/sp_tca_heft_scheduler.h` | SP-TCA-HEFT、筛选级别与剪枝记录 |
| `hcds/fcfs_scheduler.h` | 静态 FCFS、严格运行时 FCFS |
| `hcds/simulator.h` | 固定映射模拟器 |
| `hcds/simulation_types.h` | 计划、任务 / 传输记录、模拟结果 |
| `hcds/event_queue.h` | 事件队列 |
| `hcds/link_reservation_table.h` | 链路预约表 |
