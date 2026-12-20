#pragma once

#include "hcds/processor_set.h"
#include "hcds/task.h"

namespace hcds {

// 计算任务在所有内存可行处理器上的平均执行时间。
// 无可行处理器时抛出 std::domain_error。
double average_computation_cost(
    const Task& task,
    const ProcessorSet& processors);

}  // namespace hcds