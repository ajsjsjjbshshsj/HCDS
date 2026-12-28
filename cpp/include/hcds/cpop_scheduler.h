#pragma once

#include "hcds/dag.h"
#include "hcds/processor_set.h"
#include "hcds/scheduling_cost.h"
#include "hcds/simulation_types.h"

#include <optional>
#include <vector>

namespace hcds {

struct CpopResult {
    SimulationPlan plan;
    // 秩、优先级和起止时间均按 TaskId 索引。
    std::vector<double> upward_ranks;
    std::vector<double> downward_ranks;
    std::vector<double> priorities;
    std::vector<TaskId> critical_path;
    std::optional<ProcessorId> critical_processor;  // 空图无关键处理器。
    std::vector<TaskId> scheduling_order;
    std::vector<double> start_times;
    std::vector<double> finish_times;
    double predicted_makespan = 0.0;
};

// Topcuoglu, Hariri & Wu (2002), Section 4.3, Fig. 5.
class CpopScheduler {
public:
    // HCDS 的工作量、处理器速度与内存约束。plan 可交给 Simulator。
    CpopResult schedule(const Dag& dag, const ProcessorSet& processors,
                        const StaticCommunicationCosts& communication) const;

    // 原论文的任意计算时间矩阵 W[task][processor]。所有组合均可行，
    // DAG 仅提供依赖和消息大小。仅供静态规划，模拟器仍使用 MI 和 MI/s。
    CpopResult schedule_with_costs(const Dag& dag,
                                   const std::vector<std::vector<double>>& execution_times,
                                   const StaticCommunicationCosts& communication) const;
};

}  // namespace hcds
