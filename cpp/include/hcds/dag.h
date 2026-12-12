#pragma once

#include "hcds/task.h"

#include <vector>

namespace hcds {

struct Edge {
    TaskId to;  // 起点由邻接表的行号表示。
    double data_size_bytes;
};

class Dag {
public:
    // 三个数值字段均须有限且非负，否则抛出 std::invalid_argument。
    TaskId add_task(double workload_mi, double memory_demand_mb);
    // 越界抛出 std::out_of_range，自环和重复边抛出 std::invalid_argument。
    // 多节点环留到整图检查时检测。
    void add_dependency(TaskId from, TaskId to, double data_size_bytes);

    const std::vector<Task>& tasks() const { return tasks_; }
    const std::vector<std::vector<Edge>>& adjacency() const { return adjacency_; }

    // 有环时抛出 std::runtime_error，不向调用方返回部分顺序。
    std::vector<TaskId> topological_order() const;
    bool is_acyclic() const;

private:
    std::vector<TaskId> kahn_order() const;

    std::vector<Task> tasks_;
    std::vector<std::vector<Edge>> adjacency_;
};

}  // namespace hcds
