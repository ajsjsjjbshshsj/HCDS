#include "hcds/simulator.h"
#include "communication_engine.h"
#include "simulation_runtime.h"

#include <cstddef>
#include <queue>
#include <set>
#include <stdexcept>
#include <utility>
#include <variant>
#include <vector>

namespace hcds {
namespace {

// 处理器映射已由 TaskStateMachine 校验。槽内顺序仅约束启动，
// 不能作为真实的数据依赖写入 DAG，否则会改变 ready_time 和通信记录。
void validate_execution_order(const Dag& dag, std::size_t processor_count,
                              const SimulationPlan& plan) {
    if (plan.execution_order.size() != processor_count) {
        throw std::invalid_argument("expected one execution order per processor");
    }
    const auto n = dag.tasks().size();
    std::vector<bool> seen(n, false);
    std::vector<TaskId> next(n, n);  // n 表示该槽没有下一项。
    std::vector<std::size_t> indegree(n, 0);
    for (ProcessorId p = 0; p < processor_count; ++p) {
        TaskId previous = n;
        for (const auto id : plan.execution_order[p]) {
            if (id >= n || seen[id] || plan.processor_for_task[id] != p) {
                throw std::invalid_argument("unknown, repeated or misplaced task in execution order");
            }
            seen[id] = true;
            if (previous != n) {
                next[previous] = id;
                ++indegree[id];
            }
            previous = id;
        }
    }

    // Kahn 判环：依赖边和相邻槽内任务的顺序边一起计数、一起消去。
    for (TaskId id = 0; id < n; ++id) {
        if (!seen[id]) {
            throw std::invalid_argument("missing task in execution order");
        }
        for (const auto& edge : dag.adjacency()[id]) {
            ++indegree[edge.to];
        }
    }
    std::queue<TaskId> ready;
    for (TaskId id = 0; id < n; ++id) {
        if (indegree[id] == 0) {
            ready.push(id);
        }
    }
    std::size_t visited = 0;
    while (!ready.empty()) {
        const auto id = ready.front();
        ready.pop();
        ++visited;
        for (const auto& edge : dag.adjacency()[id]) {
            if (--indegree[edge.to] == 0) {
                ready.push(edge.to);
            }
        }
        if (next[id] != n && --indegree[next[id]] == 0) {
            ready.push(next[id]);
        }
    }
    if (visited != n) {
        throw std::invalid_argument("execution order conflicts with DAG dependencies");
    }
}

}  // namespace

SimulationResult Simulator::run(const Dag& dag, const ProcessorSet& processors,
                                const NetworkTopology& topology, const SimulationPlan& plan) const {
    dag.topological_order();
    validate_processor_network_mapping(processors, topology);
    SimulationResult result;
    detail::TaskStateMachine tasks(dag, processors, plan);
    const bool ordered = !plan.execution_order.empty();
    if (ordered) {
        validate_execution_order(dag, processors.size(), plan);
    }
    std::vector<std::size_t> cursor(ordered ? processors.size() : 0, 0);
    detail::CommunicationEngine network(dag, processors, topology, plan, result);
    std::vector<detail::ProcessorRuntime> slots(processors.size());
    EventQueue events;

    // 仅唤醒释放了计算槽或收到新任务的处理器，按处理器 ID 固定入队次序。
    std::set<ProcessorId> active;
    const auto mark_ready = [&](TaskId id, double now) {
        tasks.ready(id, now);
        const auto& task = tasks.get(id);
        if (!ordered) {
            slots[task.processor_id].enqueue(task);
        }
        active.insert(task.processor_id);
    };
    for (const auto& task : dag.tasks()) {
        if (tasks.can_ready(task.id)) {
            mark_ready(task.id, 0);
        }
    }

    double now = 0;
    std::vector<TaskId> arrivals;
    for (;;) {
        // 本批只收集请求和到达通知，不启动计算或预约链路。
        while (!events.empty() && events.next_time() == now) {
            const auto event = events.pop();
            if (const auto* done = std::get_if<ComputeComplete>(&event.completion)) {
                tasks.complete(done->task_id, now);
                slots[done->processor_id].release(done->task_id);
                active.insert(done->processor_id);
                for (const auto& edge : dag.adjacency()[done->task_id]) {
                    tasks.predecessor_completed(edge.to);
                }
                network.producer_completed(done->task_id, arrivals);
            } else {
                network.hop_completed(std::get<HopComplete>(event.completion), arrivals);
            }
        }
        network.reserve_batch(now, events);
        for (const auto id : arrivals) {
            tasks.input_arrived(id);
            if (tasks.can_ready(id)) {
                mark_ready(id, now);
            }
        }
        arrivals.clear();
        for (const auto p : active) {
            if (ordered) {
                const auto& order = plan.execution_order[p];
                if (!slots[p].idle() || cursor[p] == order.size()) {
                    continue;
                }
                // 只让队首进入派发堆。后续任务即便先 Ready，也不能越过它。
                const auto& head = tasks.get(order[cursor[p]]);
                if (head.state != TaskState::Ready) {
                    continue;
                }
                slots[p].enqueue(head);
            }
            slots[p].dispatch(now, tasks, events);
            if (ordered) {
                ++cursor[p];
            }
        }
        active.clear();

        if (events.empty()) {
            break;
        }
        // 若本轮生成了零时长操作，堆顶仍为 now，继续同一时刻的下一批。
        now = events.next_time();
    }

    std::move(tasks).finalize(result);
    return result;
}

}  // namespace hcds
