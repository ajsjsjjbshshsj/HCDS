#include "hcds/processor_set.h"

#include <cmath>
#include <stdexcept>
#include <string>

namespace hcds {

ProcessorId ProcessorSet::add_processor(double speed, double capacity, NetworkNodeId node) {
    if (!std::isfinite(speed) || speed <= 0) {
        throw std::invalid_argument("compute_speed_mi_per_s must be finite and positive");
    }
    if (!std::isfinite(capacity) || capacity < 0) {
        throw std::invalid_argument("memory_capacity_mb must be finite and nonnegative");
    }
    const auto id = size();//处理器ID
    processors_.push_back({id, speed, capacity, node});
    return id;
}

bool ProcessorSet::is_memory_feasible(ProcessorId id, double demand) const {
    const auto& processor = get_processor(id);
    if (!std::isfinite(demand) || demand < 0) {
        throw std::invalid_argument("memory_demand_mb must be finite and nonnegative");
    }
    return demand <= processor.memory_capacity_mb;
}

double ProcessorSet::execution_time(const Task& task, ProcessorId id) const {
    if (!is_memory_feasible(id, task.memory_demand_mb)) {
        throw std::domain_error("task exceeds processor memory capacity");
    }
    if (!std::isfinite(task.workload_mi) || task.workload_mi < 0) {
        throw std::invalid_argument("workload_mi must be finite and nonnegative");
    }
    const double seconds = task.workload_mi / get_processor(id).compute_speed_mi_per_s;
    if (!std::isfinite(seconds)) {
        throw std::overflow_error("execution time overflow");
    }
    return seconds;
}

void validate_processor_network_mapping(const ProcessorSet& processors,
                                        const NetworkTopology& topology) {
    for (ProcessorId id = 0; id < processors.size(); ++id) {
        const auto node = processors.get_processor(id).network_node_id;
        if (!topology.has_node(node)) {
            throw std::out_of_range("processor " + std::to_string(id) +
                                    " references missing node " + std::to_string(node));
        }
    }
}

}  // namespace hcds
