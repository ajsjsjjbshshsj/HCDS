#include "hcds/fcfs_scheduler.h"
#include "communication_engine.h"
#include "simulation_runtime.h"

#include <algorithm>
#include <cstddef>
#include <functional>
#include <optional>
#include <queue>
#include <stdexcept>
#include <string>
#include <utility>
#include <variant>
#include <vector>

namespace hcds {
namespace {

struct Input {
    TaskId source;
    std::size_t edge_index;
    double bytes;
};

// 只试算路径。某个输入不可达时放弃整组，不能留下预约或传输记录。
std::optional<std::vector<TransferRecord>> routes_for(
    TaskId id, ProcessorId target, const std::vector<Input>& inputs,
    const detail::TaskStateMachine& tasks, const ProcessorSet& processors,
    const NetworkTopology& topology) {
    std::vector<TransferRecord> routes;
    const auto destination = processors.get_processor(target).network_node_id;
    for (const auto& input : inputs) {
        const auto p = tasks.get(input.source).processor_id;
        if (p == target) {
            continue;
        }
        const auto source = processors.get_processor(p).network_node_id;
        auto path = topology.find_route(source, destination, input.bytes);
        if (!path) {
            return std::nullopt;
        }
        routes.push_back({input.source, id, input.edge_index, input.bytes,
                          std::move(path->nodes), std::move(path->links), {}});
    }
    return routes;
}

// 没有合适的空闲槽时，只有等待可容纳任务的忙槽才可能改变结果。
bool try_bind(const Task& task, const std::vector<Input>& inputs,
              const ProcessorSet& processors, const NetworkTopology& topology,
              const std::vector<detail::ProcessorRuntime>& slots,
              detail::TaskStateMachine& tasks, detail::CommunicationEngine& network) {
    bool busy_candidate = false;
    for (ProcessorId p = 0; p < processors.size(); ++p) {
        if (!processors.is_memory_feasible(p, task.memory_demand_mb)) {
            continue;
        }
        if (!slots[p].idle()) {
            busy_candidate = true;
            continue;
        }
        auto routes = routes_for(task.id, p, inputs, tasks, processors, topology);
        if (!routes) {
            continue;
        }
        tasks.bind(task, processors, p);
        // 同处理器及零跳输入立即交付，其他输入由末跳事件交付。
        auto immediate = inputs.size();
        for (auto& route : *routes) {
            if (!route.route_links.empty()) {
                --immediate;
            }
            network.submit_transfer(std::move(route));
        }
        for (std::size_t i = 0; i < immediate; ++i) {
            tasks.input_arrived(task.id);
        }
        return true;
    }
    if (!busy_candidate) {
        throw std::domain_error("no memory-feasible reachable processor for task " +
                                std::to_string(task.id));
    }
    return false;
}

}  // namespace

SimulationResult StrictFcfsScheduler::run(const Dag& dag, const ProcessorSet& processors,
                                          const NetworkTopology& topology) const {
    dag.topological_order();
    validate_processor_network_mapping(processors, topology);
    SimulationResult result;
    detail::TaskStateMachine tasks(dag);
    detail::CommunicationEngine network(topology, result);
    std::vector<detail::ProcessorRuntime> slots(processors.size());
    EventQueue events;

    // 反向索引只保存需要目标端点的正字节输入。零字节边在前驱完成时直接交付。
    std::vector<std::vector<Input>> inputs(dag.tasks().size());
    using Entry = std::pair<double, TaskId>;
    std::priority_queue<Entry, std::vector<Entry>, std::greater<Entry>> waiting;
    for (const auto& task : dag.tasks()) {
        const auto& edges = dag.adjacency()[task.id];
        for (std::size_t i = 0; i < edges.size(); ++i) {
            if (edges[i].data_size_bytes > 0) {
                inputs[edges[i].to].push_back({task.id, i, edges[i].data_size_bytes});
            }
        }
        if (tasks.can_ready(task.id)) {
            tasks.ready(task.id, 0);
            waiting.emplace(0, task.id);
        }
    }

    // 单独保留已选出的队首，防止后续同刻轮次中的小 ID 将它替换。
    std::optional<TaskId> head;
    bool bound = false;
    double now = 0;
    std::vector<TaskId> arrivals;
    for (;;) {
        while (!events.empty() && events.next_time() == now) {
            const auto event = events.pop();
            if (const auto* done = std::get_if<ComputeComplete>(&event.completion)) {
                tasks.complete(done->task_id, now);
                slots[done->processor_id].release(done->task_id);
                for (const auto& edge : dag.adjacency()[done->task_id]) {
                    tasks.predecessor_completed(edge.to);
                    if (edge.data_size_bytes == 0) {
                        tasks.input_arrived(edge.to);
                    }
                    if (tasks.predecessors_done(edge.to)) {
                        waiting.emplace(now, edge.to);
                        if (tasks.can_ready(edge.to)) {
                            tasks.ready(edge.to, now);
                        }
                    }
                }
            } else {
                network.hop_completed(std::get<HopComplete>(event.completion), arrivals);
            }
        }
        for (const auto id : arrivals) {
            tasks.input_arrived(id);
            if (tasks.can_ready(id)) {
                tasks.ready(id, now);
            }
        }
        arrivals.clear();

        while (head || !waiting.empty()) {
            if (!head) {
                head = waiting.top().second;
                waiting.pop();
            }
            const auto id = *head;
            if (!bound) {
                bound = try_bind(dag.tasks()[id], inputs[id], processors, topology,
                                 slots, tasks, network);
                if (bound && tasks.can_ready(id)) {
                    tasks.ready(id, now);
                }
            }
            if (!bound || tasks.get(id).state != TaskState::Ready) {
                break;
            }
            auto& slot = slots[tasks.get(id).processor_id];
            slot.enqueue(tasks.get(id));
            slot.dispatch(now, tasks, events);
            head.reset();
            bound = false;
        }
        // 同时最多一个队首等待网络。新申请的零时长跳也必须到下一轮才完成。
        network.reserve_batch(now, events);
        if (events.empty()) {
            break;
        }
        now = events.next_time();
    }

    std::move(tasks).finalize(result);
    // 在线绑定顺序可能不同于源任务顺序，保持公共结果的排列约定。
    std::sort(result.transfers.begin(), result.transfers.end(), [](const auto& a, const auto& b) {
        return std::pair{a.source_task_id, a.dependency_order} <
               std::pair{b.source_task_id, b.dependency_order};
    });
    return result;
}

}  // namespace hcds
