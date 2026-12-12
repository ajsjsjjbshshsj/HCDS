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
