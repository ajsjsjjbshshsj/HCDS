#pragma once

#include "step45_cases.h"
#include <map>
#include <optional>
#include <stdexcept>
#include <tuple>

namespace workloads {
// CCR 只依赖输入。相同消息和有序处理器对复用一次寻路，不共享调度器的任何状态。
inline std::optional<double> ccr(const step45::Case& c, std::size_t edges) {
    using hcds::ProcessorId;
    double computation = 0, communication = 0;
    const auto& tasks = c.dag.tasks();
    std::map<std::tuple<ProcessorId, ProcessorId, double>, std::optional<double>> costs;
    for (const auto& t : tasks) {
        double total = 0;
        std::size_t count = 0;
        for (ProcessorId p = 0; p < c.ps.size(); ++p) {
            if (!c.ps.is_memory_feasible(p, t.memory_demand_mb)) continue;
            total += c.ps.execution_time(t, p);
            ++count;
        }
        if (!count) return std::nullopt;
        computation += total / count;
        for (const auto& e : c.dag.adjacency()[t.id]) {
            if (e.data_size_bytes == 0) continue;
            double service = 0;
            std::size_t pairs = 0;
            for (ProcessorId p = 0; p < c.ps.size(); ++p) {
                if (!c.ps.is_memory_feasible(p, t.memory_demand_mb)) continue;
                for (ProcessorId q = 0; q < c.ps.size(); ++q) {
                    if (p == q || !c.ps.is_memory_feasible(q, tasks[e.to].memory_demand_mb)) continue;
                    auto [it, fresh] = costs.try_emplace(std::make_tuple(p, q, e.data_size_bytes));
                    if (fresh) {
                        const auto route = c.net.find_route(c.ps.get_processor(p).network_node_id,
                            c.ps.get_processor(q).network_node_id, e.data_size_bytes);
                        if (route) it->second = route->estimated_time_s;
                    }
                    if (it->second) {
                        service += *it->second;
                        ++pairs;
                    }
                }
            }
            if (!pairs) return std::nullopt;
            communication += service / pairs;
        }
    }
    if (computation <= 0) return std::nullopt;
    return edges ? (communication / edges) / (computation / tasks.size()) : 0;
}
}  // namespace workloads
