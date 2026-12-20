#include "hcds/task_rank.h"

#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <vector>

namespace hcds {

std::vector<double> compute_upward_ranks(
    const Dag& dag,
    const ProcessorSet& processors,
    const StaticCommunicationCosts& communication) {

    if (communication.processor_count() != processors.size()) {
        throw std::invalid_argument("communication matrix size must match processor count");
    }

    const auto order = dag.topological_order();
    std::vector<double> ranks(dag.tasks().size(), 0.0);
    // 逆拓扑序保证读取后继的秩时，它已经计算完毕。
    for (auto it = order.rbegin(); it != order.rend(); ++it) {
        const TaskId id = *it;
        const double avg_w = average_computation_cost(dag.tasks()[id], processors);
        double max_successor_cost = 0.0;
        for (const Edge& edge : dag.adjacency()[id]) {
            const double avg_c = communication.average_cost(edge.data_size_bytes);
            const double candidate_cost = avg_c + ranks[edge.to];
            if (!std::isfinite(candidate_cost)) {
                throw std::overflow_error("communication plus successor rank overflow");
            }
            max_successor_cost = std::max(max_successor_cost, candidate_cost);
        }
        // 出口任务没有后继，最大后继成本保持为零。
        ranks[id] = avg_w + max_successor_cost;
        if (!std::isfinite(ranks[id])) {
            throw std::overflow_error("upward rank overflow");
        }
    }
    return ranks;
}

}  // namespace hcds
