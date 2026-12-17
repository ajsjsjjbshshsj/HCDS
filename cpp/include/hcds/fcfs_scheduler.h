#pragma once

#include "hcds/dag.h"
#include "hcds/processor_set.h"
#include "hcds/simulation_types.h"

namespace hcds {

// 通信无感知的静态 FCFS 调度器。
//
// 1. 按预计可分配时间和 TaskId 升序处理任务。
// 2. 优先选择 ID 最小的空闲且内存可行的处理器。
// 3. 若当前没有空闲的可行处理器，选择最早空闲者，
//    空闲时间相同时选择 ID 较小者。
// 4. 规划阶段忽略通信成本，实际通信由模拟器评估。
// 5. 无内存可行处理器时抛出 std::domain_error。
class FcfsScheduler {
public:
    SimulationPlan schedule(
        const Dag& dag,
        const ProcessorSet& processors
    ) const;
};

}  // namespace hcds