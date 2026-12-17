#pragma once

#include "hcds/processor_set.h"

#include <vector>

namespace hcds {

struct SimulationPlan {
    std::vector<ProcessorId> processor_for_task;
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
