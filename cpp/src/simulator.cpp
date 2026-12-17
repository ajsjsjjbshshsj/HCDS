#include "hcds/simulator.h"
#include "communication_engine.h"
#include "simulation_runtime.h"
#include "simulation_time.h"

#include <algorithm>
#include <set>
#include <utility>
#include <variant>

namespace hcds {

SimulationResult Simulator::run(const Dag& dag, const ProcessorSet& processors,
                                const NetworkTopology& topology, const SimulationPlan& plan) const {
    dag.topological_order();
    validate_processor_network_mapping(processors, topology);
    SimulationResult result;
    detail::TaskStateMachine tasks(dag, processors, plan);
    detail::CommunicationEngine network(dag, processors, topology, plan, result);
    std::vector<detail::ProcessorRuntime> slots(processors.size());
    EventQueue events;

    // 仅唤醒释放了计算槽或收到新任务的处理器，按处理器 ID 固定入队次序。
    std::set<ProcessorId> active;
    const auto enqueue = [&](TaskId id, double now) {
        tasks.ready(id, now);
        const auto& task = tasks.get(id);
        slots[task.processor_id].enqueue(task);
        active.insert(task.processor_id);
    };
    for (const auto& task : dag.tasks()) {
        if (tasks.can_ready(task.id)) {
            enqueue(task.id, 0);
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
                enqueue(id, now);
            }
        }
        arrivals.clear();
        for (const auto p : active) {
            slots[p].dispatch(now, tasks, events);
        }
        active.clear();

        if (events.empty()) {
            break;
        }
        // 若本轮生成了零时长操作，堆顶仍为 now，继续同一时刻的下一批。
        now = events.next_time();
    }

    result.tasks = std::move(tasks).take_completed();
    for (const auto& task : result.tasks) {
        result.makespan_s = std::max(result.makespan_s, task.finish_time_s);
        result.total_computation_time_s = detail::add_time(
            result.total_computation_time_s, task.finish_time_s - task.start_time_s);
    }
    return result;
}

}  // namespace hcds
