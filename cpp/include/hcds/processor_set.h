#pragma once

#include "hcds/network_topology.h"
#include "hcds/task.h"

#include <cstddef>
#include <vector>

namespace hcds {

using ProcessorId = std::size_t;

struct Processor {
    ProcessorId id;
    double compute_speed_mi_per_s;
    double memory_capacity_mb;
    NetworkNodeId network_node_id;
};

class ProcessorSet {
public:
    ProcessorId add_processor(double compute_speed_mi_per_s, double memory_capacity_mb,
                              NetworkNodeId network_node_id);
    const Processor& get_processor(ProcessorId id) const { return processors_.at(id); }
    std::size_t size() const { return processors_.size(); }
    bool contains(ProcessorId id) const { return id < size(); }
    bool is_memory_feasible(ProcessorId id, double memory_demand_mb) const;
    double execution_time(const Task& task, ProcessorId id) const;

private:
    std::vector<Processor> processors_;
};

// 分别构造完两组对象后，在首次使用前检查跨对象引用。
void validate_processor_network_mapping(const ProcessorSet& processors,
                                        const NetworkTopology& topology);

}  // namespace hcds
