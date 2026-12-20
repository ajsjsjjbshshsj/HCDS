#include "simulation_runtime.h"
#include "simulation_time.h"

#include <algorithm>
#include <limits>
#include <sstream>
#include <stdexcept>

namespace hcds::detail {
namespace {

const char* state_name(TaskState state) {
    switch (state) {
        case TaskState::Waiting: return "Waiting";
        case TaskState::Ready: return "Ready";
        case TaskState::Running: return "Running";
        case TaskState::Completed: return "Completed";
    }
    throw std::logic_error("unknown task state");
}

}  // namespace

TaskStateMachine::TaskStateMachine(const Dag& dag)
    : remaining_(dag.tasks().size()) {
    tasks_.reserve(dag.tasks().size());//预留空间
    for (const auto& task : dag.tasks()) {
        tasks_.push_back({task.id, std::numeric_limits<ProcessorId>::max(), 0});
        for (const auto& edge : dag.adjacency()[task.id]) {
            ++remaining_[edge.to].predecessors;//前驱任务数量增加
            ++remaining_[edge.to].inputs;//输入数量增加
        }
    }
}//构造函数完成

TaskStateMachine::TaskStateMachine(const Dag& dag, const ProcessorSet& processors,
                                   const SimulationPlan& plan) : TaskStateMachine(dag) {
    if (plan.processor_for_task.size() != dag.tasks().size()) {
        throw std::invalid_argument("plan must assign exactly one processor per task");
    }//计划必须为每个任务分配一个处理器
    for (const auto& task : dag.tasks()) {
        bind(task, processors, plan.processor_for_task[task.id]);
    }
}

void TaskStateMachine::bind(const Task& task, const ProcessorSet& processors, ProcessorId p) {
    auto& record = tasks_.at(task.id);
    if (record.processor_id != std::numeric_limits<ProcessorId>::max()) {
        throw std::logic_error("task already bound");
    }
    if (!processors.contains(p)) {
        throw std::out_of_range("unknown processor");//计划引用未知处理器
    }
    record.execution_time_s = processors.execution_time(task, p);
    record.processor_id = p;
}

void TaskStateMachine::predecessor_completed(TaskId id) {
    auto& count = remaining_.at(id).predecessors;
    if (count == 0) {
        throw std::logic_error("unexpected predecessor completion");
    }
    --count;
}

void TaskStateMachine::input_arrived(TaskId id) {
    auto& pending = remaining_.at(id);
    if (pending.inputs <= pending.predecessors) {
        throw std::logic_error("input without a completed predecessor");
    }
    --pending.inputs;//输入数量减少
}//输入到达

bool TaskStateMachine::can_ready(TaskId id) const {
    const auto& pending = remaining_.at(id);
    return get(id).state == TaskState::Waiting && !pending.predecessors && !pending.inputs;
}

void TaskStateMachine::ready(TaskId id, double now) {
    validate_time(now);
    if (!can_ready(id)) {
        throw std::logic_error("task cannot become ready");
    }
    auto& task = tasks_[id];
    task.state = TaskState::Ready;
    task.ready_time_s = now;
}

void TaskStateMachine::start(TaskId id, double now) {
    validate_time(now);
    auto& task = tasks_.at(id);
    if (task.processor_id == std::numeric_limits<ProcessorId>::max() ||
        task.state != TaskState::Ready || now < task.ready_time_s) {
        throw std::logic_error("invalid task start");
    }
    task.state = TaskState::Running;
    task.start_time_s = now;
}

void TaskStateMachine::complete(TaskId id, double now) {
    validate_time(now);
    auto& task = tasks_.at(id);
    if (task.state != TaskState::Running ||
        now != finish_time(task.start_time_s, task.execution_time_s)) {
        throw std::logic_error("invalid task completion");
    }
    task.state = TaskState::Completed;
    task.finish_time_s = now;
}

std::vector<TaskRecord> TaskStateMachine::take_completed() && {
    std::ostringstream blocked;
    for (const auto& task : tasks_) {
        if (task.state != TaskState::Completed) {
            const auto& left = remaining_[task.task_id];
            blocked << " task " << task.task_id << " " << state_name(task.state)
                    << " predecessors=" << left.predecessors << " inputs=" << left.inputs;
        }
    }
    if (!blocked.str().empty()) {
        throw std::runtime_error("simulation deadlock: event queue drained;" + blocked.str());
    }
    return std::move(tasks_);
}

void TaskStateMachine::finalize(SimulationResult& result) && {
    result.tasks = std::move(*this).take_completed();
    for (const auto& task : result.tasks) {
        result.makespan_s = std::max(result.makespan_s, task.finish_time_s);
        result.total_computation_time_s = add_time(
            result.total_computation_time_s, task.finish_time_s - task.start_time_s);
    }
}

void ProcessorRuntime::enqueue(const TaskRecord& task) {
    if (task.state != TaskState::Ready) {
        throw std::logic_error("expected a ready task");
    }
    ready_.emplace(task.ready_time_s, task.task_id);
}

void ProcessorRuntime::dispatch(double now, TaskStateMachine& tasks, EventQueue& events) {
    if (running_ || ready_.empty()) {
        return;
    }
    const auto id = ready_.top().second;
    const auto& task = tasks.get(id);
    const double finish = finish_time(now, task.execution_time_s);
    tasks.start(id, now);
    ready_.pop();
    running_ = id;
    events.push(finish, ComputeComplete{id, task.processor_id});
}

void ProcessorRuntime::release(TaskId id) {
    if (running_ != id) {
        throw std::logic_error("processor released by wrong task");
    }
    running_.reset();
}

}  // namespace hcds::detail
