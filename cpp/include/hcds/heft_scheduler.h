#pragma once

#include "hcds/dag.h"
#include "hcds/processor_set.h"
#include "hcds/scheduling_cost.h"
#include "hcds/simulation_types.h"

#include <vector>

namespace hcds {

struct HeftResult {
    SimulationPlan plan;

    std::vector<double> upward_ranks;
    std::vector<TaskId> scheduling_order;

    std::vector<double> start_times;
    std::vector<double> finish_times;

    double predicted_makespan = 0.0;
};

// 经典 HEFT：按向上秩放置，插入式选择 EFT 最小的可行处理器。
// EFT 相同时保留较小的处理器 ID。只返回规划结果，评价交给 Simulator。
class HeftScheduler {
public:
    HeftResult schedule(
        const Dag& dag,
        const ProcessorSet& processors,
        const StaticCommunicationCosts& communication) const;
};

}  // namespace hcds