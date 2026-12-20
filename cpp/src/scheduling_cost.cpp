#include "hcds/scheduling_cost.h"

#include <cstddef>
#include <stdexcept>
#include <string>

namespace hcds {

double average_computation_cost(
    const Task& task,
    const ProcessorSet& processors) {

    std::size_t count = 0;
    double mean = 0.0;
    for (ProcessorId id = 0; id < processors.size(); ++id) {
        if (!processors.is_memory_feasible(id, task.memory_demand_mb)) {
            continue;
        }
        const double seconds = processors.execution_time(task, id);
        ++count;
        // 用增量法求平均值，避免直接累加执行时间导致中间总和溢出。
        mean += (seconds - mean) / static_cast<double>(count);
    }
    if (count == 0) {
        throw std::domain_error("no memory-feasible processor for task " +
                                std::to_string(task.id));
    }
    return mean;
}

}  // namespace hcds
