#pragma once

#include "hcds/dag.h"
#include "hcds/network_topology.h"
#include "hcds/processor_set.h"
#include "hcds/scheduling_cost.h"
#include "hcds/simulation_types.h"

#include <vector>

namespace hcds {

struct ProcessorTrial {
    ProcessorId processor_id;
    double data_ready_time_s;
    double start_time_s;
    double finish_time_s;
};

struct TcaHeftResult {
    SimulationPlan plan;
    std::vector<double> upward_ranks;
    std::vector<TaskId> scheduling_order;

    // 按 TaskId 索引。每行按处理器 ID 记录完整试排，SP 省略被剪位置。
    std::vector<std::vector<ProcessorTrial>> trials;
    std::vector<double> data_ready_times;
    std::vector<double> start_times;
    std::vector<double> finish_times;
    double predicted_makespan = 0;

    // Full 及其派生策略记录获选方案。外层为提交顺序，内层 hops 为路径顺序。
    // 只供诊断，重放只接收 plan，运行时独立申请每一跳。
    std::vector<TransferRecord> reservations;
};

// 两个入口只用 rank_costs 计算 HEFT 顺序。具体放置均按消息大小静态选路。
class TopologyNoQueueScheduler {
public:
    TcaHeftResult schedule(const Dag& dag, const ProcessorSet& processors,
                           const NetworkTopology& topology,
                           const StaticCommunicationCosts& rank_costs) const;
};

class FullTcaHeftScheduler {
public:
    TcaHeftResult schedule(const Dag& dag, const ProcessorSet& processors,
                           const NetworkTopology& topology,
                           const StaticCommunicationCosts& rank_costs) const;
};

}  // namespace hcds
