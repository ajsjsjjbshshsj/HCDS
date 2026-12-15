#pragma once

#include "hcds/dag.h"
#include "hcds/event_queue.h"
#include "hcds/simulation_types.h"

#include <functional>
#include <optional>
#include <queue>
#include <utility>
#include <vector>

namespace hcds::detail {

class TaskStateMachine {
public:
    TaskStateMachine(const Dag& dag, const ProcessorSet& processors, const SimulationPlan& plan);

    const TaskRecord& get(TaskId id) const { return tasks_.at(id); }
    void predecessor_completed(TaskId id);
    void input_arrived(TaskId id);
    bool can_ready(TaskId id) const;
    void ready(TaskId id, double now);
    void start(TaskId id, double now);
    void complete(TaskId id, double now);
    std::vector<TaskRecord> take_completed() &&;

private:
    struct Remaining {
        std::size_t predecessors = 0;
        std::size_t inputs = 0;
    };
    std::vector<Remaining> remaining_;
    std::vector<TaskRecord> tasks_;
};

class ProcessorRuntime {
public:
    void enqueue(const TaskRecord& task);
    void dispatch(double now, TaskStateMachine& tasks, EventQueue& events);
    void release(TaskId id);

private:
    using Entry = std::pair<double, TaskId>;
    std::priority_queue<Entry, std::vector<Entry>, std::greater<Entry>> ready_;
    std::optional<TaskId> running_;
};

}  // namespace hcds::detail
