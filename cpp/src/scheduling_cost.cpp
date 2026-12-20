#include "hcds/scheduling_cost.h"

#include <cmath>
#include <cstddef>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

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

namespace {

void validate_data_size(double data_size_bytes) {
    if (!std::isfinite(data_size_bytes) || data_size_bytes < 0.0) {
        throw std::invalid_argument("data_size_bytes must be finite and nonnegative");
    }
}

void validate_bandwidth(double bandwidth, const char* name) {
    if (!std::isfinite(bandwidth) || bandwidth <= 0.0) {
        throw std::invalid_argument(std::string(name) + " must be finite and positive");
    }
}

void validate_startup(double startup, const char* name) {
    if (!std::isfinite(startup) || startup < 0.0) {
        throw std::invalid_argument(std::string(name) + " must be finite and nonnegative");
    }
}

// 调用前先验证所有输入。零字节依赖只保留先后约束，不计启动时延。
double transfer_cost(double data_size_bytes, double bandwidth, double startup) {
    if (data_size_bytes == 0.0) {
        return 0.0;
    }
    const double cost = data_size_bytes / bandwidth + startup;
    if (!std::isfinite(cost)) {
        throw std::overflow_error("communication cost overflow");
    }
    return cost;
}

}  // namespace

double average_communication_cost(
    double data_size_bytes,
    double average_bandwidth_bytes_per_s,
    double average_startup_time_s) {
    validate_data_size(data_size_bytes);
    validate_bandwidth(average_bandwidth_bytes_per_s, "average_bandwidth_bytes_per_s");
    validate_startup(average_startup_time_s, "average_startup_time_s");
    return transfer_cost(data_size_bytes, average_bandwidth_bytes_per_s, average_startup_time_s);
}

StaticCommunicationCosts::StaticCommunicationCosts(
    std::vector<std::vector<double>> bandwidth_bytes_per_s,
    std::vector<double> startup_time_s)
    : bandwidth_bytes_per_s_(std::move(bandwidth_bytes_per_s)),
      startup_time_s_(std::move(startup_time_s)) {
    const auto n = processor_count();
    if (n == 0 || bandwidth_bytes_per_s_.size() != n) {
        throw std::invalid_argument("expected one bandwidth row and startup per processor");
    }

    std::size_t pairs = 0;
    for (ProcessorId from = 0; from < n; ++from) {
        const auto& row = bandwidth_bytes_per_s_[from];
        if (row.size() != n) {
            throw std::invalid_argument("bandwidth matrix must be square");
        }
        const double startup = startup_time_s_[from];
        validate_startup(startup, "startup_time_s");
        average_startup_ += (startup - average_startup_) / static_cast<double>(from + 1);

        // 每个跨处理器方向等权。先平均速率，再用消息大小除以均值。
        for (ProcessorId to = 0; to < n; ++to) {
            if (from == to) {
                continue;
            }
            validate_bandwidth(row[to], "bandwidth_bytes_per_s");
            ++pairs;
            average_bandwidth_ += (row[to] - average_bandwidth_) / static_cast<double>(pairs);
        }
    }
}

double StaticCommunicationCosts::average_cost(double data_size_bytes) const {
    if (processor_count() == 1) {
        validate_data_size(data_size_bytes);
        return 0.0;
    }
    return average_communication_cost(data_size_bytes, average_bandwidth_, average_startup_);
}

double StaticCommunicationCosts::cost(ProcessorId from, ProcessorId to,
                                      double data_size_bytes) const {
    if (from >= processor_count() || to >= processor_count()) {
        throw std::out_of_range("invalid processor ID for static communication");
    }
    validate_data_size(data_size_bytes);
    if (from == to) {
        return 0.0;
    }
    return transfer_cost(data_size_bytes, bandwidth_bytes_per_s_[from][to], startup_time_s_[from]);
}

}  // namespace hcds
