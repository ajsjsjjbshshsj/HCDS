#pragma once

#include "hcds/processor_set.h"

#include <optional>
#include <vector>

namespace hcds {

struct SimulationPlan {
    std::vector<ProcessorId> processor_for_task;
    // 外层为空时按 (ready_time, TaskId) 派发。否则每台处理器一行，
    // 只固定该槽的执行次序，启动时间由实际输入到达和槽释放决定。
    std::vector<std::vector<TaskId>> execution_order{};
};

enum class TaskState { Waiting, Ready, Running, Completed };

struct TaskRecord {
    TaskId task_id;
    ProcessorId processor_id;
    double execution_time_s;
    TaskState state = TaskState::Waiting;
    double ready_time_s = 0;
    double start_time_s = 0;
    double finish_time_s = 0;
};

struct HopRecord {
    LinkId link_id;
    double start_time_s;
    double finish_time_s;
    double waiting_time_s;
    // 同一时刻内的请求批次，从 0 开始。规划和独立日历没有模拟轮次。
    std::optional<std::size_t> request_round{};
};

struct TransferRecord {
    TaskId source_task_id;
    TaskId destination_task_id;
    std::size_t dependency_order;  // 源任务出边列表中的下标。
    double data_size_bytes;
    std::vector<NetworkNodeId> route_nodes;
    std::vector<LinkId> route_links;
    std::vector<HopRecord> hops;
};

struct SimulationResult {
    std::vector<TaskRecord> tasks;  // 按 TaskId 索引。
    std::vector<TransferRecord> transfers;
    double makespan_s = 0;
    double total_computation_time_s = 0;
    double total_communication_service_time_s = 0;
    double total_link_wait_time_s = 0;
};

}  // namespace hcds
