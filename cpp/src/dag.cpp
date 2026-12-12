#include "hcds/dag.h"

#include <cmath>
#include <queue>
#include <stdexcept>

namespace hcds {
namespace {

void require_nonnegative(double value, const char* message) {
    // NaN 与零比较时不会小于零，因此需要单独检查有限性。
    if (!std::isfinite(value) || value < 0) {
        throw std::invalid_argument(message);
    }
}

}  // namespace

TaskId Dag::add_task(double workload_mi, double memory_demand_mb) {
    require_nonnegative(workload_mi, "workload_mi must be finite and nonnegative");
    require_nonnegative(memory_demand_mb, "memory_demand_mb must be finite and nonnegative");
    const TaskId id = tasks_.size();
    tasks_.push_back({id, workload_mi, memory_demand_mb});
    try {
        adjacency_.emplace_back();
    } catch (...) {
        // 即使内存分配失败，也保证每个任务恰有一行出边。
        tasks_.pop_back();
        throw;
    }
    return id;
}

void Dag::add_dependency(TaskId from, TaskId to, double data_size_bytes) {
    if (from >= tasks_.size() || to >= tasks_.size()) {
        throw std::out_of_range("dependency endpoint is not a valid task ID");
    }
    if (from == to) {
        throw std::invalid_argument("self-loop is not allowed");
    }
    require_nonnegative(data_size_bytes, "data_size_bytes must be finite and nonnegative");
    auto& outgoing = adjacency_[from];
    for (const auto& edge : outgoing) {
        if (edge.to == to) {
            throw std::invalid_argument("duplicate dependency");
        }
    }
    outgoing.push_back({to, data_size_bytes});
}

std::vector<TaskId> Dag::kahn_order() const {
    // 剩余入度只属于本轮遍历，保留原图以便重复排序。
    std::vector<std::size_t> indegree(tasks_.size(), 0);
    for (const auto& outgoing : adjacency_) {
        for (const auto& edge : outgoing) {
            ++indegree[edge.to];
        }
    }

    std::queue<TaskId> ready;
    for (TaskId id = 0; id < tasks_.size(); ++id) {
        if (indegree[id] == 0) {
            ready.push(id);
        }
    }

    std::vector<TaskId> order;
    order.reserve(tasks_.size());
    while (!ready.empty()) {
        const auto from = ready.front();
        ready.pop();
        order.push_back(from);
        for (const auto& edge : adjacency_[from]) {
            // 最后一个前驱被移除时，后继才会入队一次。
            if (--indegree[edge.to] == 0) {
                ready.push(edge.to);
            }
        }
    }
    return order;
}

std::vector<TaskId> Dag::topological_order() const {
    auto order = kahn_order();
    if (order.size() != tasks_.size()) {
        throw std::runtime_error("dependency cycle detected: no complete topological order");
    }
    return order;
}

bool Dag::is_acyclic() const {
    return kahn_order().size() == tasks_.size();
}

}  // namespace hcds
