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
    explicit TaskStateMachine(const Dag& dag);
    void bind(const Task& task, const ProcessorSet& processors, ProcessorId processor);
    bool predecessors_done(TaskId id) const { return remaining_.at(id).predecessors == 0; }
    TaskStateMachine(const Dag& dag, const ProcessorSet& processors, const SimulationPlan& plan);

    const TaskRecord& get(TaskId id) const { return tasks_.at(id); }//获取任务记录
    void predecessor_completed(TaskId id);//前驱任务完成
    void input_arrived(TaskId id);//输入到达
    bool can_ready(TaskId id) const;//是否可以就绪
    void ready(TaskId id, double now);//就绪
    void start(TaskId id, double now);//开始
    void complete(TaskId id, double now);//完成
    std::vector<TaskRecord> take_completed() &&;//获取完成任务
    void finalize(SimulationResult& result) &&;

private:
    struct Remaining {
        std::size_t predecessors = 0;//前驱任务数量
        std::size_t inputs = 0;//输入数量
    };
    std::vector<Remaining> remaining_;//剩余任务
    std::vector<TaskRecord> tasks_;//任务记录
};

class ProcessorRuntime {
public:
    bool idle() const { return !running_; }
    void enqueue(const TaskRecord& task);//入队
    void dispatch(double now, TaskStateMachine& tasks, EventQueue& events);//调度
    void release(TaskId id);//释放

private:
    using Entry = std::pair<double, TaskId>;
    std::priority_queue<Entry, std::vector<Entry>, std::greater<Entry>> ready_;
    std::optional<TaskId> running_;
};

}  // namespace hcds::detail
