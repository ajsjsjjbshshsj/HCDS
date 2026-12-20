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

}  // namespace hcds
