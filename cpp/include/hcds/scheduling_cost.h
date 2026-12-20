#pragma once

#include "hcds/processor_set.h"
#include "hcds/task.h"

#include <cstddef>
#include <vector>

namespace hcds {

// 计算任务在所有内存可行处理器上的平均执行时间。
// 无可行处理器时抛出 std::domain_error。
double average_computation_cost(
    const Task& task,
    const ProcessorSet& processors);

// 静态平均通信成本：data_size_bytes / average_bandwidth_bytes_per_s
// + average_startup_time_s。零字节返回 0。非法参数抛 std::invalid_argument，
// 结果溢出抛 std::overflow_error。
double average_communication_cost(
    double data_size_bytes,
    double average_bandwidth_bytes_per_s,
    double average_startup_time_s);

// 静态规划参数。B[from][to] 为有向带宽（bytes/s），L[from] 为发送端启动时间（s）。
// 按 ProcessorId 索引，忽略对角线。调用方须与 ProcessorSet 使用相同的编号和规模。
class StaticCommunicationCosts {
public:
    StaticCommunicationCosts(std::vector<std::vector<double>> bandwidth_bytes_per_s,
                             std::vector<double> startup_time_s);

    std::size_t processor_count() const { return startup_time_s_.size(); }
    // 排序时尚未确定两端处理器，使用预先计算的平均带宽和平均启动时间。
    double average_cost(double data_size_bytes) const;
    // 放置时给定源和目标处理器，按方向取值。同处理器通信成本为零。
    double cost(ProcessorId from, ProcessorId to, double data_size_bytes) const;

private:
    std::vector<std::vector<double>> bandwidth_bytes_per_s_;
    std::vector<double> startup_time_s_;
    double average_bandwidth_ = 0.0;
    double average_startup_ = 0.0;
};

}  // namespace hcds
