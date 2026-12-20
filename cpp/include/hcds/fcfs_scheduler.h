#pragma once

#include "hcds/dag.h"
#include "hcds/processor_set.h"
#include "hcds/simulation_types.h"

namespace hcds {

// 通信无感知的静态 FCFS 调度器。
//
// 1. 从前驱已全部分配的候选中按（预计可分配时间，TaskId）取最小者。
// 2. 优先选择 ID 最小的空闲且内存可行的处理器。
// 3. 若当前没有空闲的可行处理器，选择最早空闲者，
//    空闲时间相同时选择 ID 较小者。
// 4. 仅返回映射。规划忽略通信，模拟时允许后分配的任务先启动。
// 5. 无内存可行处理器时抛出 std::domain_error。
class FcfsScheduler {
public:
    SimulationPlan schedule(
        const Dag& dag,
        const ProcessorSet& processors
    ) const;
};

// 在线全局队列。队首等待计算槽或输入时，其他任务均不得启动。
// 必须返回运行记录，仅重放处理器映射会丢失队首阻塞。
class StrictFcfsScheduler {
public:
    SimulationResult run(const Dag& dag, const ProcessorSet& processors,
                         const NetworkTopology& topology) const;
};

}  // namespace hcds
