# Step 2 · 合成集群输入格式

[五份样例](../examples/basic_cluster/)均为合成参数，不代表实际硬件。当前没有 CSV 加载器。文件使用 UTF-8、逗号分隔、首行字段名，列顺序如下。所有字段必填，不允许空值。ID 是无量纲非负整数（C++ size_t），物理量是有限 double，使用小数点。每张实体表按主键从 0 连续递增排列，第 i 个数据行（从 0 计）对应第 i 次添加返回的 ID。不同表的 ID 独立编号。

| 文件 | 字段 | 类型与范围 | 单位或关系 |
| --- | --- | --- | --- |
| network_nodes.csv | node_id | ID | 主键 |
| | label | 非空字符串 | 显示名，可重复 |
| network_links.csv | link_id | ID | 主键 |
| | from_node_id | ID | 外键 → network_nodes.node_id，起点 |
| | to_node_id | ID | 外键 → network_nodes.node_id，终点，不能等于起点 |
| | bandwidth_bytes_per_s | double > 0 | bytes/s |
| | latency_s | double ≥ 0 | s |
| processors.csv | processor_id | ID | 主键 |
| | compute_speed_mi_per_s | double > 0 | MI/s |
| | memory_capacity_mb | double ≥ 0 | 十进制 MB |
| | network_node_id | ID | 外键 → network_nodes.node_id，可共享 |
| tasks.csv | task_id | ID | 主键 |
| | workload_mi | double ≥ 0 | MI |
| | memory_demand_mb | double ≥ 0 | 十进制 MB |
| dependencies.csv | from_task_id | ID | 外键 → tasks.task_id，前驱 |
| | to_task_id | ID | 外键 → tasks.task_id，后继 |
| | data_size_bytes | double ≥ 0 | bytes |

每条网络链路只表示一个方向。允许同向平行链路，按 link_id 区分。处理器建好后调用 validate_processor_network_mapping 检查端点。1 MB = 1,000,000 bytes。

依赖表以 (from_task_id, to_task_id) 为联合主键，无独立行 ID。不得自环、重复或形成有向环。按行序添加到前驱的出边列表。零字节仍保留依赖，跳过路由查询。任务表不含释放时间和处理器分配。

## Step 4.4 计划与重放输出

[`tca_heft_demo`](../examples/tca_heft_demo.cpp) 输出[样例 CSV](../examples/tca_heft_trace.csv)。此表独立于上面的五张输入表。首行为字段名，ID 和下标从 0 开始，时刻与等待均以秒计。不适用的字段留空。

| 列 | 定义 |
|---|---|
| `strategy`、`phase` | `no_queue` 或 `full`，分别列出 `plan` 规划和 `replay` 模拟记录 |
| `kind`、`task_id` | `task` 为任务，`hop` 为实际存在的一跳，后者的任务 ID 指接收任务 |
| `processor_id`、`slot_index` | 仅任务行使用，表示处理器及任务在该槽最终执行序列中的下标 |
| `source_task_id`、`dependency_order`、`hop_index`、`link_id` | 仅逐跳行使用。与接收任务 ID 一起标识同一依赖的同一跳。出边下标按源任务的邻接表计 |
| `data_size_bytes`、`commit_index` | 消息字节数和 Full 计划的逐跳预约提交序号。重放没有规划提交序号。无排队组没有计划逐跳行 |
| `ready_s`、`start_s`、`finish_s`、`wait_s` | 任务行的就绪时刻取全部输入到齐时刻。逐跳行的可申请时刻取生产者完成或上一跳结束时刻。等待为开始减就绪或可申请时刻 |

同机、零字节和零跳输入均不生成逐跳行。逐跳行的文件顺序不能代替实际服务次序。按策略、阶段和链路分组后，用正时长区间的起点恢复服务先后。样例不包含同刻事件的轮次编号。
