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

## Step 4.5 诊断输出

[五张表](../examples/step45/)由[案例程序](../examples/step45_diagnostics.cpp)以 UTF-8、逗号分隔、首行列名写出。秒为时间单位，所有 ID 和顺序下标从 0 开始。空字段表示不适用或无分歧，布尔量取 0 或 1。输入定义随 [v1 构造代码](../examples/step45_cases.h)保存，参数见[实验计划](experiment_plan.md#step-45-诊断验收)。

- `case_id` 为输入键。前缀 two、shared、split、three 分别对应例一、共享和独立末跳、例三。d、w、t、b 为例中的参数，y 表示额外出口工作量（MI）。slot_15_17_16 是 Step 4.4 的平行链路例。
- `variant` 区分 full、fixed、moved、mapping_only、no_queue。依次为独立 Full、指定原案、单项改放、Full 仅传映射、拓扑无排队对照。映射对照的槽序从运行后的非同时启动记录读取。所有改放案独立重放，不能按原案的跳下标跨方案拼接。
- [cases.csv](../examples/step45/cases.csv) 每输入一行。version 为样例版本，exits 为出口数，structure 标明 isolated（两条可隔离单跳）、one_exit、three_senders 或 other。first_diff_task 为按 Full 放置顺序首个映射或相对槽序分歧的任务。reversal 表示至少一条链路首对反转，join_delayed 表示 J 的实际启动晚于计划，二者均针对 Full。heft_s 为 HEFT 预测。full_plan_s、full_replay_s、fixed_s、moved_s 分别为 Full 预测、Full 重放、原案重放、改放重放工期。move_task、from、to 指明手工改放的任务和处理器。delta_s = fixed_s − moved_s，outcome 标记 better、equal、worse 或 not_paired。
- [tasks.csv](../examples/step45/tasks.csv) 每任务一行。processor、slot 确定映射和槽内位置，placement 是规划放置顺序。ready、start、finish 为输入到齐、启动、完成时刻，plan 前缀区分规划值。
- [hops.csv](../examples/step45/hops.csv) 每跳一行。source、destination、edge（源出边下标）、hop、link 组成跳键，bytes 为消息大小。commit 为按 Full 获选预约展开的提交顺序。r、s、f、wait 为申请、开始、结束、等待。position 仅对同链路正时长服务编号，plan 前缀对应规划。round 是同刻轮次，request_index 是实际全局申请顺序。first_flip 的 plan_first、replay_first 标识每条链路首次交换的两跳。
- [inputs.csv](../examples/step45/inputs.csv) 每依赖一行，含直达输入。plan_arrival、arrival 是计划和实际交付时刻。wait 是实际各跳等待之和，other、slot、start、exposed 依次为其他输入最晚到达、前一槽任务完成、消费者启动和[可影响启动的等待](algorithm_plan.md#判断汇合是否被推迟)。三张明细表的 on_chain 标记从实际工期终点沿制约关系回溯是否经过本项。
- [calendar.csv](../examples/step45/calendar.csv) 仅为两条竞争输入的独立日历试算，记录 B→J、A→X 的开始与结束及 J、X 的预计完成。此表不使用 Full 的日历。

## Step 5.1 改放与消融输出

[四张 CSV](../examples/step51/)使用 Step 4.5 相同的编码、单位与编号规则。新增 case_id 由[边界构造](../examples/step51_cases.h)定义。策略 full、x_only、j_only、planned、no_slots、joint 依次对应原 Full、只看 X、只看 J、保留规划顺序、忽略槽等待、联合评分。空字段表示不适用。槽序如 `[0 1][2 3][]`，按处理器 ID 递增，每个方括号内按执行顺序列任务 ID。

- [runs.csv](../examples/step51/runs.csv) 每输入、策略一行。tasks 为任务数，feasible_trials 为常规可行位置试排总数，projections 为两案局部试算次数（含被隔离检查拒绝的尝试），compared 为两案均可比较的步骤数，moved 为采纳数，first_diff_task 为与 Full 首次选不同位置的任务，slots 是最终计算槽序。plan_s 是按常规日历的预计工期。replay_s、full_s、heft_s 分别为本策略、原 Full、HEFT 的模拟工期。compute_s、service_s、wait_s 为累计计算、通信服务、链路等待。links 为全部有向链路数，可按实验计划计算全网利用率。
- [steps.csv](../examples/step51/steps.csv) 每个启用策略的每个单输入出口一行。未进入该结构的任务仍计入 runs 的分母。用 case_id、strategy、step（放置下标）定位，task 为 X。记录 reason、当步可行位置数、局部试算次数、默认位置、通过比较条件的本地位置、两案比较值及实际提交位置。
- [pairs.csv](../examples/step51/pairs.csv) 每个可比前缀两行。case_id、step 及 prefix 确定共同前缀，choice 取 keep 或 local，slots 为加入 X 后的前缀槽序。x、a、j、b 是 X、A、J、B 的 ID。link 为冲突链路，request_x、request_j 为两份输入申请时刻。f 表示 A→X，e 表示 B→J。带 plan 前缀的是常规预约，未带前缀的区间是修正值。本地交付的 f 区间为空。plan、corrected、free 对应常规、修正、忽略槽等待的 X 与 J 完成时刻，other 为 R，q 为联合比较值。replay_x、replay_j、replay_s 是两案按 Full 排完剩余任务后重放得到的完成时刻与工期。表中所有时间用秒。
- [timings.csv](../examples/step51/timings.csv) 按 case_id 和 strategy 关联，ns1 至 ns5 为从空日历开始的五次独立调度耗时，median_ns 为中位数，单位纳秒。只要求汇总可复算，跨机数值允许变化。

## Step 5.2 剪枝与计时输出

[生成工具](../examples/step52_ablation.cpp)输出 UTF-8 CSV，表头固定。案例键为 `case`。策略键 `mode` 取 full、ordered、lower、capacity、slot。每个实例的全部策略共用同一输入，只有通过逐项核验的完整运行可用于比较。

- [cases.csv](../examples/step52/cases.csv) 每个输入一行。group 为 legacy、probe 或 layered。后者的名称含拓扑、处理器数、汇合入度、工作量模式和 seed，前两类种子留空。tasks、edges、processors、links 为图与资源规模，ccr 为放置前计算的比值，ccr_status 取 ok 或 no_pair，后者数值留空。predicted_s、makespan_s 为 Full 的规划和重放秒数。transfers、plan_hops、replay_hops 为获选传输数及两阶段的总跳数。
- [counts.csv](../examples/step52/counts.csv) 按 case 和 mode 关联。feasible 为 Full 的可行位置数，trials 为实际完整试排次数。lower、capacity、slot 是按首次命中计数的互斥淘汰数，zero 与 numeric 是已计入 trials 的零时长和数值不确定回退。min_loss_s 为所有被剪位置在 Full 中的 EFT 减去当时 U 的最小值，单位秒，必须严格为正，无剪枝留空。
- [proofs.csv](../examples/step52/proofs.csv) 只保留四张定向图的 J，按 case、mode 和访问顺序排列。task、processor 为位置，action 为 evaluated、zero、numeric 或对应的淘汰层级。L_s 是排序下界，U_s 是试排前的当前最佳值，首次为空。full_eft_s 从独立的 Full 读取，只用于复核。容量证据另列 link、deadline_s、begin_s、end_s、demand_lower_s 和 free_upper_s，依次为链路 ID、最晚计算起点上界、窗口两端、需求下界及容量上界。时间均用秒，缺失证据留空。
- [timings.csv](../examples/step52/timings.csv) 与 [timings_gcc.csv](../examples/step52/timings_gcc.csv) 分别来自 MSVC 与 GCC。每个 case、mode 的 t1_ns 至 t5_ns 是五次独立调度耗时，median_ns 是中位数，单位纳秒。工具本机重跑时只写 timings.csv。带 `--verify-only` 时只生成前三张确定性表。

## Step 6 配对实验输出

[冻结清单](../examples/step6/manifest.csv)以 case 为键，split 区分 legacy、dev 与 holdout。family A、B 是正式研究的两类输入，C 是额外的压力测试。shape、topology、rounds、seed、target、ccr 分别为图形、拓扑、同步轮数、种子、目标和实际通信计算比。C 的 target=0 代表未缩放。processors、tasks、edges、links 是规模，rank_bandwidth 单位 B/s。sha256 是规范输入摘要，duplicate_of 非空者从实验剔除。legacy 只用于查重。冻结源文件键和值见 [frozen.json](../examples/step6/frozen.json)，不包含本轮结果。

[开发记录](../examples/step6/dev/)和[留出记录](../examples/step6/holdout/)按 case 关联，策略列为 mode。秒、B、MI、十进制 MB 沿用系统模型，宿主机时间另用纳秒。空字段表示不适用。数据表均使用 UTF-8 兼容的 ASCII 标签和逗号分隔，ID 从 0 开始。

| 原始表 | 读取方法 |
|---|---|
| runs.csv | 每输入每策略一行。planned_s、makespan_s 区分计划和模拟工期。compute_s、service_s、wait_s 分别是累计计算、通信服务和排队。utilization、peak 是含空闲链路的平均利用率与最高单链路利用率。trials 仅对 TCA 系列记录完整候选数。first_diff 按 Full 放置次序记录首个处理器不同的任务 ID |
| controls.csv | 五个固定触发策略、shared 及只观测的 fixed。projections 是尝试的额外投影数，triggered 为至少尝试一次的任务数，compared 是两案都可用的次数，moved 是建议改放数。后 13 列按 PlacementReason 声明次序统计互斥结果，含不满足出口条件、跳数、无竞争、多竞争者、对端非汇合出口、同刻、无反转、本地不可行、槽冲突、溢出、持平、无收益和改放。accepted 与 moved 相同，fixed 只给建议 |
| pruning.csv | 四级相对 Full 的逐例计数及最小落败秒数，沿用 Step 5.2 counts.csv 的定义 |
| diagnostics.csv | 原 Full 发生服务交换的链路数量、存在暴露等待的汇合输入数、其中位于完工追溯链上的数量，以及 joint 相对 x_only 首次改放分歧的任务 ID |
| pairs.csv | case 与 step 标识 Full 的固定前缀。x、j、a、b 和 link 是任务与链路 ID，default_p、local_p 是两个处理器。prefix、keep_slots、local_slots 逐槽用方括号列出任务次序。rf、re 是 X 和 J 输入预计申请时刻。plan_f、plan_e、corrected_f、corrected_e 用竖线分隔两端。planned、keep、local、free、free_local 分别为原计划、修正后的保留与改放、忽略槽等待的保留与改放，后缀 x、j 表示完成时刻。other 是其余已排任务最晚结束。keep_q、local_q 是联合评分，五个策略列用 1 表示改放。keep_end 和 local_end 对应两个出口重放完成时刻，keep_s 与 local_s 是从相同前缀排完后缀的模拟工期 |
| events.csv | 仅保留相对 Full 改变映射的改放策略和对应原 Full。task 行记录计算任务及处理器，hop 行记录目标、源、链路和跳号。planned_start、planned_end 为计划区间，ready、start、end 为实际就绪或逐跳申请、启动和结束 |
| strict.csv | 逐任务 ID 按顺序列出严格在线策略的处理器 ID 与启动秒数，以等号分隔，每项以竖线结束 |
| links.csv | 每个输入每策略的有向链路 ID 与忙碌秒数，以等号分隔，每项以竖线结束。省略项忙碌时间为 0，分母仍包含全部链路。单链路利用率除以本行对应工期 |
| timings.csv、timings_gcc.csv | 分别为 MSVC 与 GCC 各静态方法五次原始纳秒计时 t1_ns 至 t5_ns 以及 median_ns。单机新运行只写 timings.csv。严格在线组没有独立决策计时 |
| failures.csv | case 与失败说明。仅有表头表示没有失败。当前流程遇到核验失败即停止计时，禁止使用不完整结果 |

[汇总表](../examples/step6/summary/)的 primary 仅为 A+B。quality 相对 HEFT，contrasts 按 baseline 和 mode 比较工期，overhead 相对 Full 比较静态调度耗时，timing 另给分级剪枝及相邻层级，triggers 汇总触发与原因，prefixes 的九个组合列依次用预测方向和实际方向命名。n 是有效配对数，missing 为缺失数。better、equal、worse 对应被测组更短、相等、更长。比值为基准除以被测，delta 为基准减被测，gain 为 delta 除以基准。worst_case 按最小比值选，worst_delta_case 按最小绝对单位差值选。q1、q3 是配对值第 25、75 百分位。汇总时间与原表使用相同单位。详见[汇总程序](../examples/summarize_step6.py)。

## Step 7 复核表

[十张 CSV](../examples/step7/)采用 UTF-8、首行字段名，空字段表示不适用。原始记录、既有汇总和重建表分开保存。以下时间除 timing 外均为模拟秒。primary 只含 A、B，C 单列。

| 表 | 行与口径 |
| --- | --- |
| pruning | 分组、级别。feasible 为可行位置数，trials 为完整试排数，new_cut_cases 为本级新增排除涉及的输入数，min_loss_s 为被跳过位置相对当时 U 的最小严格落败间隔 |
| timing、contrasts、quality | 分组与成对方法，timing 再按平台区分。timing 时间为纳秒，另两表为工期。比值为 baseline / mode，delta 为 baseline − mode，正值表示节省。total_delta 为配对差值之和。quality 相对 HEFT，计算、服务、排队、利用率及最高单链路利用率均取跨例中位数 |
| placement、prefixes | 分别复核逐策略触发原因、每组固定前缀分歧与预测方向和重放方向的九种组合。分母为 0 时不计算比率 |
| interventions | 每个可比前缀一行，step 从 0 开始。keep、local 表示保留、只改放一次，q 为前缀联合值。error 为预计减重放，gain 为保留案工期减相应方案工期。has_tail、tail_in_prefix、moved、tail_decisive_loss 为 0/1。最后一项要求实际退化、未排 Y 在同槽紧接 X 启动并独自最后完工，且除 Y 外均在原工期前完成 |
| cases、timeline | 两张指定 C 图在 Full 和 joint 下的出口与事件。delay_s 为开始减就绪，shift_s 为实际开始减计划开始。hop 行 resource 为链路，task 行为处理器 |
| gap | 开发探针的单个判败记录，保留原始外扩的需求下界与空闲上界，图中按手算精度显示 |

## Step 8.2 开发集配对数据

[数据字典](step82_results.md#数据字典)说明两个构建各自的运行环境、输入摘要、候选证据、完整试排、逐轮纳秒记录、顺序、分组与选择结果。样例见 [MSVC](../examples/step82/msvc/) 与 [GCC](../examples/step82/gcc/)。轻量模式的零明细行数不能解释为零次试排。

## Step 8.3 前置成本与消融

[MSVC 样例](../examples/step83/msvc/)和 [GCC 样例](../examples/step83/gcc/)使用相同字段。下列新增字段由[审计过程](../examples/step83_audit.h)与[汇总程序](../examples/summarize_step83.py)给出。秒用 `_s`，宿主机纳秒用 `_ns`，空字段表示不适用。

| 文件 | 口径 |
|---|---|
| run.json、clock1/2.csv、timings1/2.csv.gz | 沿用 [Step 8.2 字段](step82_results.md#数据字典)，本轮使用 8306101、8306102。每轮 A 和 B 各从空计划调用一次。预热和审计不进入逐轮表 |
| audit.csv | 每例 × 9 方法 × 2 输出 × 2 路由。内存拒绝 memory、不可达 unreachable、有效 feasible 之和等于任务数乘处理器数。feasible 等于 evaluated 与 lower、capacity、slot、pre、stop 五项之和。unsafe 为没有安全证书而完整试排的有效位置数，包含在 zero 或 numeric 中，两种回退都属于 evaluated |
| audit.csv 工作量 | queries = searches + hits。searches 为真正调用寻路函数的次数，含零跳和不可达。cache 模式 entries 等于 searches。cache_build_ns 单独测量空表构造和插入。prepared_hops 为准备无队列界时访问的跳数，trial_hops 为实际试排的预约跳数，已含 partial_hops。hops 只统计获选预约。records 是保留的完整试排数，light 固定为 0 |
| positions.csv.gz | 仅四个新增方法，逐例、方法、前缀、位置。visit 从 0 开始，内存拒绝与不可达无访问编号。initial_s 是 L₀，certified 为 0 时以 0 排序。checks 为空、L、LC。pre 将 lower_s 记为 L₀，其余认证位置记无排队界。eft_s 来自对照 Full。routes、hops 描述完整位置的潜在工作量。stop 的 processed_hops、partial_ready_s、partial_bound_s 记录实际中止证据。容量证据六列沿用上一步 |
| trials.csv.gz | 九个方法各存一份实际完成的处理器试排，仅完整试排可以更新 incumbent_s。其余缓存及输出模式由 C++ 等价检查覆盖 |
| groups.csv、work.csv | 分组的逐例中位比、分位数、顺序与进程敏感性、最差值沿用上一步。work 仅汇总 light，每例每方法每路由只计一次。primary 为 A+B，C 单列。cases.csv 可从原始计时重建，故不重复归档 |

## Step 8.4 多时间窗数据

参考[MSVC](../examples/step84/msvc/)和 [GCC](../examples/step84/gcc/)。[实验协议](step84_protocol.md)固定 11 种方法、两种输出与两种路由。同一对内均使用相同设置，light 为轻量，cold 为不跨候选缓存。模拟和界取秒，实测 T 取纳秒。位置为输入、任务与候选处理器三元组。

| 表 | 口径 |
|---|---|
| run.json、clock1/2.csv、timings1/2.csv.gz、groups.csv | 同 [Step 8.2](step82_results.md#数据字典)，置乱种子为 8406101 和 8406102。每输入 80 个比较，每进程各 10 轮。额外分组 extra 沿用旧 slot 相对 lower 的增量定义，不代表多窗新增 |
| audit.csv | 每例每方法每输出每路由。feasible = evaluated + lower + capacity + slot。numeric、zero 是 evaluated 的子集。新增六组的 capacity 包含直接紧窗及 subwindow，后者不可再相加。records 为保留明细数。searches 和 hits 分别为实际寻路与命中。trial_hops 为实际试排跳数。tasks、reservations、hops 和 makespan_s 核对提交与重放 |
| audit.csv 中窗口工作量 | 仅新增六组采集。envelopes 是实际单包络查询数。windows 计后缀端点、限窗端点对或快速树读根批次，含歧义回退重扫。queries 是全部空闲容量上下界查询次数。ambiguous 为空闲轴或需求外界提示过载、原轴复核未证实的次数。shared 为单窗通过后子窗阶段实际访问的共享链路数，multiple 为其中截止上界有差异的链路。propagations 为查旧日历的非末跳数，delayed 为其中被推迟的跳数 |
| work.csv | 每组、方法、路由只取 light 汇总，峰值取最大，其他计数取和。peak_bytes 为同时存活的多窗链路桶、跳数组和[扫描器工作区](step84_scan.md#复杂度与记录)的容器容量字节峰值，排除原有日历、单窗共用数组、分配器开销及程序其他内存。旧组的额外工作量字段为 0，表示未收集 |
| positions.csv.gz、trials.csv.gz | 位置表只存新六组，试排表存全部方法。沿用 Step 8.2 的前缀、访问号、U、完整 EFT 与单窗字段。checks 为空、L 或 LC。subwindow 为子窗证据标志。members 以竖线分隔被计入的跳，单项为远端正消息编号及路径内跳号，用半角冒号连接，两者从 0 起。deadlines 按后缀服务量描述共享类型，old_upstream 只表示上游有旧记录，不保证传递后真推迟 |
| gains.csv | 对照 A 与 B 保留的试排集合大小 kept_a、kept_b。added 为 A 保留而 B 排除，lost 反向计算，net 为两者之差，common 为共同保留。added_cases、lost_cases 为各自覆盖的输入数。相对原三级新增看 slot 对 fast，隔离多窗用 tight 对 fast |
| witnesses.csv | 从位置表筛出 fast 与 propfast 各自相对同释放界单窗新增的全部子窗证据。kept_方法 为该位置是否经对应方法完整试排。同一位置可在两种释放界下各有一行 |
| marginal.csv | 主组轻量下按是否至少新增一次排除分组，added 与 no_added 为事后标签。net_extra_ns 为逐例中位时间差 T(B)−T(A) 之和。仅有新增且无反向损失时除以新增位置数得到 ns_per_added，其他情况留空。计入所有输入上的检查及省下的试排，不能据此直接推算单次扫描时间 |
| [local.csv](../examples/step84/local.csv)、[upstream.csv](../examples/step84/upstream.csv) | 前者为从头调度的过载与打平整图，字段同位置表。后者为给定局部前缀，每行一种消息次序、旧占用截止、方法、U、完整试排 EFT、传播推迟数和判败证据。均在开发主组外 |

## Step 8.5 自适应剪枝数据

[归档](../examples/step85/)的一级为直接紧窗，二级为其后的完整子窗。投入正式测量前先用[校准](../examples/calibrate_step85.py)冻结开关。一级特征分档由 A、B 开发集的 6100 生成。6101 的标签和时间、C 探针均不用于训练。模拟时间为秒，所有带 ns 后缀的列为宿主机纳秒。

| 文件 | 记录含义 |
|---|---|
| probes.csv.gz | 同一 Full 前缀上的任务、处理器、bin、hit1、hit2、numeric、round、batch 与六个批计时。0 为下界，1 为强制一级，2 为强制两级。c 只筛选，t 含必要试排。每值为 8 次合计纳秒。6 轮正反平衡，均不提交。分解方法见[协议](step85_protocol.md) |
| model.csv | stage、bin 各一行。n 为强制前级后到达数，hits 为该级判败数。saved_ns 仅在判败者中平均，check_ns 为增量检查费，gain_ns 是估计净节省，observed_ns 为实际两条诊断路径时间差均值。benefit 和 predict 是两个开关位。other 前缀表示 6101，other_error_ns = 6100 估计 − 6101 观察。缺样留空 |
| run.json、clock1/2.csv、timings1/2.csv.gz | [Step 8.2 口径](step82_results.md#数据字典)。使用进程种子 8506101、8506102。每例 26 个算法组合，交叉两种输出与两种路由。首次不完整预跑不入表 |
| audit.csv | 沿用 Step 8.4 逐端点计数。feature_ns 为特征构造，pressure_ns 为压力曲线，decision_ns 为两级开关，check_ns 为直接紧窗及子窗检查。仅在审计端记录，含时钟扰动。未插入分项计时的历史方法不能按零成本解释。peak_bytes 仍仅是多窗工作区，不含特征标记与压力曲线 |
| positions.csv.gz | 新增 9 个方法逐一记录原 tight 到达第一级的每个位置（case、task、processor），含前缀号 prefix、实际访问次序 visit、winner、当时 U、下界及 Full 真实 EFT。bin1、bin2 为分档编号，-1 表示未到达。on 表示启用。hit1 与 hit2 分别是独立固定检查能否排除及能否额外排除，未启用也有标签。numeric 表示启用后实际数值回退。全量低级判败和回退在 C++ 逐一复核 |
| trials.csv.gz | 16 个方法实际保留的试排。shadow 的筛选动作与 multi 一致，强制试排包括下界在内的所有位置，实际判败数为零 |
| groups.csv、work.csv、gains.csv | 分组配对统计、轻量输出逐方法工作量和按位置的新增/损失。primary 仅 A+B，C 另列。small 为主组任务数不超过 24。no_single、no_multi、no_adaptive 为主组中 lower 到 tight、tight 到 fast、lower 到 multi 分别无新增排除。分组可重叠。单例 cases.csv 从原始计时重建 |
| gates.csv | 每级 arrived 到达、enabled 启用、possible 在已到达者中可判败、hits 启用且判败、cuts 实际排除。numeric 为启用后回退。false_enabled、missed 分别为启用未命中、条件漏检。all_possible、all_missed 包括因上级跳过而未到达的机会。enable_rate 分母为到达数，hit_rate、false_rate 为启用数，miss_rate 与 all_miss_rate 分母为各自的机会数。零分母留空 |

## Step 8.6 结构与公开工作流

[MSVC 样例](../examples/step86/msvc/)与 [GCC 样例](../examples/step86/gcc/)同构。公开输入另见[转换格式](step86_sources.md#输入格式与离线复核)。行顺序、缺失处理和分母见[协议](step86_protocol.md)及[汇总器](../examples/summarize_step86.py)。

- `inputs.csv` 每配置一行，case 唯一。group 表示来源组，family、topology、arrival、speed、layout、seed、primary 描述构造。tasks、edges、processors、degree、max_indegree 分别为任务、边、处理器数、构造入度和实际最大入度。target 为目标 CCR，0 表示未调。actual 为复算值。latency 单位 s，work_mi 和 bytes 为全图总量。shared_edges 统计 Full 已选路径中与同一接收任务另一输入共用有向链路的消息数，每条消息至多记一次。queued_hops、wait_s、makespan_s 为独立重放中等待为正的跳数、总等待与整图工期。拒收配置单列 `rejected.csv`，含原因和两个 CCR。
- `dag.txt.gz` 用 case 行分段，依次保存 rank、task、edge、processor、nodes 和 link 记录，保留插入次序。按[系统模型](system_model.md)的单位解读。`manifest.csv` 保存 case、group、split 与按编号的结构、带权 DAG、完整输入三个 SHA-256。结构摘要不判断图同构。数字以 double 的十六进制表示归一化，避免等值打印差异。
- `positions.csv.gz` 每个可行位置一行，按 case、prefix、task、processor 标识。visit 为排序后的访问位置，winner 为获选处理器。incumbent_s 空白表示当时没有上界。lower_s 和 eft_s 为下界与原 Full 的实值。方法标志 1 包含下界排除。packed 与 tight、single 与 multi 分别强制逐位一致。bin 为一级档位，−1 表示未到达。shared、indegree 和 tight_numeric 用于共享、入度和数值回退诊断。
- `audit.csv` 逐配置逐方法记录可行数、实际完整试排数 evaluated、各级排除、窗口查询、路径与试排跳数、工作区峰值字节和特征、决策、检查的诊断纳秒数。`work.csv` 分组汇总并保留并列。诊断时钟不做总时间的分解。
- `gains.csv` 中 kept_a 为左方保留位置数，added 为仅右侧排除，lost 为仅左侧排除。high 和 shared 子集以实际位置属性为准。`gates.csv` 区分阶段到达、开启、可判、命中、漏判、此前跳过，thin 含未见档 unseen。比率无分母时空白。不同分组有交叠。
- `clock1/2.csv` 和 `timings1/2.csv.gz` 沿用 Step 8.2 的独立进程、次序、轮次、纳秒和分辨率字段。a_trials、b_trials 是输出明细数量，轻量模式均为 0。实际试排查 evaluated。`cases.csv` 和 `groups.csv` 报告配对时间比、差值、顺序和进程敏感性。n_bases 计来源组，不能等同于独立样本数。`run.json` 保存环境、构建、进程与摘要。

## Step 8.7 分组留出数据

[冻结版本](../examples/step87/frozen.json)按 LF 归一化保存协议、算法、校验程序、生成器及输入的 SHA-256。公开来源另以原字节检查上游 JSON，见[来源表](step87_sources.md)。[历史排除清单](../examples/step87/history.csv)包含 source、case、shape_sha256。[留出清单](../examples/step87/manifest.csv)在首次调度前固定，design.csv 保留其前 18 列的构造参数。split、shape_sha256、dag_sha256、input_sha256 依次表示分区、按编号的有向结构、带权 DAG 和全输入摘要。source 为历史批次，留出行的 group 为基础图 ID，family 为负载类别。不同网络变体共享 group。分组查[统计协议](step87_statistics.md)。

[MSVC 归档](../examples/step87/msvc/)和 [GCC 归档](../examples/step87/gcc/)继承 [8.6 字段](#step-86-结构与公开工作流)。每个目录的 run.json 另记冻结提交 commit、源码锁摘要 lock、独立静态导出进程 catalog。rejected.csv 只有表头表示没有拒收。异常时原目录的 failure.txt 记录中断阶段和错误，失败的实验不能建成完整归档。

| 文件 | 一行或一区块的含义 |
|---|---|
| dag.txt.gz、replay.txt.gz | 按 case 顺序保存完整输入和 [Full 计划与重放](step87_replay.md)，包括未选中的真实 EFT。所有方法用同一计划与重放校验，重复的相同轨迹只存一份 |
| positions.csv.gz、audit.csv | 9 个核心方法的逐位置标记与逐例计数，沿用 8.6 的候选口径。incumbent_s 是该候选试排前的上界 |
| positions_slot.csv.gz | 原 slot 的全部访问位置和动作，保留截止、链路、窗端点、需求下界和空闲上界。numeric、zero 回退仍计入 evaluated |
| positions_controls.csv.gz、controls.csv | pressure、predict、shadow 到达可选检查的位置及两级开关，hit1、hit2 为冻结固定组提供的判败机会。controls 另含 slot 的计数。shadow 实际完整试排所有位置 |
| opportunities.csv、work.csv、gains.csv、gates.csv | 逐例并列、相对 tight 的新增与丢失、相对 slot 双向差异、multi 开启与漏检，以及分组工作量、交叉判败和分级机会。未采集的诊断量留空 |
| timings1.csv.gz、timings2.csv.gz、clock1.csv、clock2.csv | 原始纳秒计时、每轮先后次序与两个独立进程的分辨率。a_trials、b_trials 仅为明细行数 |
| cases.csv、groups.csv | 本轮用两端各自的时间中位数计算配对比，早期阶段的逐轮比口径保留不动。区间和两种最差例见[逐例与跨例统计](step87_statistics.md#逐例与跨例统计) |

**逐例漏检勘误。** 冻结程序的 outcomes.csv 中 missed 读取未赋值的 Counter 键，默认值为 0。保留该表仅用于核验冻结程序的原样输出。使用 [opportunities.csv](../examples/step87/msvc/opportunities.csv) 替代该表。一级 possible 为 tight 的可判败次数，hits 为 multi 的实际判败次数，missed = possible − hits。thin_missed 包含低支持及未见档，unseen_missed 只计未见档，relax_missed 为放宽下限后仍漏掉的一级机会。二级 before_gate 和 reached_missed 分别为到达前漏掉的机会与到达后未利用的机会。见[重算程序](../examples/holdout_opportunities.py)与[回归](../examples/test_holdout_opportunities.py)。

## Step 8.8a 跨架构补充实验

[字段和复算入口](../examples/extension/README.md#记录定义)列出原始记录、逐位置标志、打包许可及互斥的机会分类。[统计协议](window_statistics.md)规定主机、配置和基础图层次，时钟为 ns。公开输入的单位、缺失值和来源处理详见[来源说明](window_sources.md)。不改写 Step 8.7 输入或输出。

## Step 8.9 放置与整图工期

[Step 8.9 数据字典](../examples/placement89/README.md#数据字典)区分冻结输入、前缀比较、完整调度、时间线、配对时钟和关键链。主目标 M 的单位为模拟秒，T 的原始单位为宿主机纳秒。

## Step 8.10 调度次序与未来通信

[数据字典](../examples/order810/README.md#数据字典)区分预注册清单、开发回归、逐步放置、预测与正式重放。九个单轮逐步留痕，六轮组合以 pick 引用获选计划。预判的延后跳次数与模拟的实际等待秒数分开记录。

## Step 8.11 单机与动态回退

[数据字典](../examples/adaptive811/README.md#数据字典)定义来源拒收与插补标记、每轮规划暴露量、比较值、进入时上界、截断位置、计时区组和事后诊断。模拟秒与宿主机纳秒分列。

## Step 8.12 七候选与后继截止

[数据字典](../examples/diverse812/README.md#数据字典)区分完整库规划任务与传输、风险、逐轮截止证据、被省略后缀、重放事件和分进程计时。单机无链路预约。错序量、规划结束、真实模拟工期的单位均为模拟秒，调度开销原始值为宿主机纳秒。

## Step 8.13 关键链预测与单机保护

[字段字典](../examples/critical813/README.md#数据字典)沿用 8.12 的计划与独立重放。新增 features.csv.gz 以 case、round、view 唯一标识六个多机轮的四种视图。projected 为模拟秒，inversions、critical、slot_edges 为计数。chain_all 和 chain_stop 的 risk 表示相对规划的非负增量，score 为保护前比较值。最终 pick 可因保护选择 serial。截断记录的 score 与 risk 均填 0，不进入完整轮误差分母。

## Step 8.14 多跳次序修正与新的停止证据

[字段说明](../examples/repair814/README.md#字段字典)沿用固定计划和重放格式。passes.csv.gz 用 case、round、pass 定位完整库每次传播，end 是模拟秒，drops、dirty 是申请键相邻下降数、发生下降的链路数。bounds.csv.gz 按 case、engine、round 记录无等待路径、保守占用和传播轮数。新引擎 risk 可为负，stop 3 表示资源总量过大，4 表示无等待完成超过后继截止。原 8.13 字段含义不变。

## Step 8.15 精确选择、停止证据与配对计时

[字段字典](../examples/bounds815/README.md#字段字典)沿用 8.14 六轮计划和单机。新 certificates 以配置、实现、轮名和 rounds 联结。stop=5 只在修正中获证后使用。记录同槽与末跳界、最近一次检查分界和下界、实际扫描、探测触发和检查次数。timing 分进程并保留合并结果，all 为两网合计，不能与 rack 或 direct 再累加。decisions 单列原始预测、单次评估与重放的区别，原始规划值查 runs.predicted。

## Step 8.16 按需检查与区组配对

[字段字典](../examples/gates816/README.md#字段字典)沿用 8.15 的计划和证据。gates 按配置、引擎、轮名联结，区分到达、允许和实际下界计算。opportunities 标出命中与漏检的工作量。timing 按同区组先取对数比，phase=pooled 保留旧口径，combined 和 all 分别表示合并负载和两网，避免重复计数。
