#pragma once

#include "hcds/dag.h"
#include "hcds/processor_set.h"
#include "hcds/scheduling_cost.h"

#include <vector>

namespace hcds {

// 逆拓扑序计算所有任务的向上秩。
// 返回值以下标 TaskId 索引。
std::vector<double> compute_upward_ranks(
    const Dag& dag,
    const ProcessorSet& processors,
    const StaticCommunicationCosts& communication);

// 按向上秩降序排列任务。ranks 按下标 TaskId 给出，长度须等于任务数。
// 秩须有限、非负且前驱秩不低于后继秩。同秩保持拓扑序。
// 有环抛 std::runtime_error，长度或秩非法抛 std::invalid_argument。
std::vector<TaskId> order_by_upward_ranks(
    const Dag& dag,
    const std::vector<double>& ranks);

}  // namespace hcds
