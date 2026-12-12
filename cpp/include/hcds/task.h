#pragma once

#include <cstddef>

namespace hcds {

using TaskId = std::size_t;

struct Task {
    TaskId id;
    double workload_mi;
    double memory_demand_mb;
};

}  // namespace hcds
