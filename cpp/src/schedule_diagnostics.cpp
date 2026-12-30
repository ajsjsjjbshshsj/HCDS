#include "hcds/schedule_diagnostics.h"
#include "simulation_time.h"

#include <algorithm>
#include <numeric>
#include <stdexcept>
#include <tuple>
#include <utility>

namespace hcds {
namespace {

void require(bool ok, const char* error) {
    if (!ok) {
        throw std::invalid_argument(error);
    }
}

struct IndexedTransfer {
    const TransferRecord* record = nullptr;
    std::size_t first_commit = 0;
};

auto index_transfers(const Dag& dag, const std::vector<TransferRecord>& transfers) {
    std::vector<std::vector<IndexedTransfer>> index;
    for (const auto& edges : dag.adjacency()) {
        index.emplace_back(edges.size());
    }
    std::size_t commit = 0;
    for (const auto& t : transfers) {
        const auto u = t.source_task_id, k = t.dependency_order;
        require(u < index.size() && k < index[u].size(), "unknown dependency");
        const auto& edge = dag.adjacency()[u][k];
        require(!index[u][k].record && t.destination_task_id == edge.to &&
                t.data_size_bytes == edge.data_size_bytes, "duplicate or inconsistent transfer");
        require(t.route_nodes.size() == t.route_links.size() + 1 &&
                t.hops.size() == t.route_links.size(), "incomplete transfer path");
        index[u][k] = {&t, commit};
        commit += t.hops.size();
    }
    return index;
}

HopTiming timing(const HopRecord& h, LinkId link, double ready, double service) {
    detail::validate_time(h.start_time_s);
    require(h.link_id == link && h.start_time_s >= ready &&
            h.waiting_time_s == h.start_time_s - ready &&
            h.finish_time_s == detail::finish_time(h.start_time_s, service) &&
            (service > 0 || h.start_time_s == ready), "inconsistent hop timing or link");
    return {ready, h.start_time_s, h.finish_time_s, h.waiting_time_s};
}

// 边按源任务和出边下标排列。零跳、本地和零字节也保留一行输入。
void align(const Dag& dag, const ProcessorSet& ps, const NetworkTopology& net,
           const SimulationPlan& plan, const SimulationResult& replay,
           const TcaHeftResult* full, ScheduleDiagnostics& out) {
    const auto actual = index_transfers(dag, replay.transfers);
    const auto planned = full ? index_transfers(dag, full->reservations) : decltype(actual){};
    const auto& mapping = plan.processor_for_task;
    std::vector<double> planned_ready(mapping.size());
    for (TaskId u = 0; u < actual.size(); ++u) {
        for (std::size_t k = 0; k < actual[u].size(); ++k) {
            const auto& edge = dag.adjacency()[u][k];
            const auto v = edge.to;
            const bool remote = mapping[u] != mapping[v] && edge.data_size_bytes > 0;
            const auto* a = actual[u][k].record;
            const auto* p = full ? planned[u][k].record : nullptr;
            require((a != nullptr) == remote && (!full || (p != nullptr) == remote),
                    "missing or unexpected transfer");
            InputImpact input{u, v, k, replay.tasks[u].finish_time_s, 0};
            double ready = full ? full->finish_times[u] : 0;
            if (a) {
                require(a->route_nodes.front() == ps.get_processor(mapping[u]).network_node_id &&
                        a->route_nodes.back() == ps.get_processor(mapping[v]).network_node_id &&
                        (!p || (p->route_nodes == a->route_nodes && p->route_links == a->route_links)),
                        "route mismatch");
                for (std::size_t j = 0; j < a->hops.size(); ++j) {
                    const auto& h = a->hops[j];
                    const auto& link = net.get_link(a->route_links[j]);
                    require(link.from == a->route_nodes[j] && link.to == a->route_nodes[j + 1] &&
                            h.request_round.has_value(), "broken route or missing replay round");
                    const auto service = link.service_time_s(a->data_size_bytes);
                    HopComparison row{u, v, k, j, link.id, a->data_size_bytes, *h.request_round,
                                      timing(h, link.id, input.arrival_s, service)};
                    if (p) {
                        row.planned = timing(p->hops[j], link.id, ready, service);
                        row.commit_index = planned[u][k].first_commit + j;
                        ready = row.planned->finish_s;
                    }
                    out.hops.push_back(row);
                    input.wait_s = detail::add_time(input.wait_s, h.waiting_time_s);
                    input.arrival_s = h.finish_time_s;
                }
            }
            if (full) {
                input.planned_arrival_s = ready;
                planned_ready[v] = std::max(planned_ready[v], ready);
            }
            out.inputs.push_back(input);
        }
    }
    require(!full || full->data_ready_times == planned_ready, "planned input arrival mismatch");
}

// 任务 0..n-1 和逐跳事件 n..n+H-1 共用下标。只保留等号成立的制约边。
using Causes = std::vector<std::vector<std::size_t>>;

void trace_links(ScheduleDiagnostics& out, std::size_t n, Causes& causes, bool compare) {
    auto& hops = out.hops;
    std::vector<std::size_t> ids(hops.size());
    std::iota(ids.begin(), ids.end(), std::size_t{0});
    auto key = [&](std::size_t i) {
        const auto& h = hops[i];
        return std::tie(h.replay.request_s, h.round, h.source, h.destination,
                        h.dependency_order, h.hop_index, h.link);
    };
    std::sort(ids.begin(), ids.end(), [&](auto a, auto b) { return key(a) < key(b); });
    for (std::size_t i = 0; i < ids.size(); ++i) {
        auto& h = hops[ids[i]];
        h.request_index = i;
        if (h.replay.start_s == h.replay.request_s) {
            causes[n + ids[i]].push_back(h.hop_index ? n + ids[i] - 1 : h.source);
        }
    }
    // 零时长不占链路，不能挤走其他申请，也不参与服务排名。
    ids.erase(std::remove_if(ids.begin(), ids.end(), [&](auto i) {
        return hops[i].replay.start_s == hops[i].replay.finish_s;
    }), ids.end());

    auto order = [&](std::vector<std::size_t>& indices, bool planning) {
        auto time = [&](auto id) -> HopTiming& {
            return planning ? *hops[id].planned : hops[id].replay;
        };
        std::sort(indices.begin(), indices.end(), [&](auto a, auto b) {
            return std::tie(hops[a].link, time(a).start_s) < std::tie(hops[b].link, time(b).start_s);
        });
        std::size_t rank = 0;
        for (std::size_t i = 0; i < indices.size(); ++i) {
            const auto id = indices[i];
            if (i == 0 || hops[indices[i - 1]].link != hops[id].link) {
                rank = 0;
            } else {
                const auto prev = indices[i - 1];
                require(time(prev).finish_s <= time(id).start_s, "link intervals overlap");
                if (!planning) {
                    require(hops[prev].request_index < hops[id].request_index,
                            "service order contradicts replay requests");
                    if (time(prev).finish_s == time(id).start_s) {
                        causes[n + id].push_back(n + prev);
                    }
                }
            }
            time(id).service_index = rank++;
        }
    };
    order(ids, false);
    if (!compare) {
        return;
    }
    auto planned = ids;
    order(planned, true);
    for (std::size_t i = 0; i < ids.size(); ++i) {
        const auto a = planned[i], b = ids[i], link = hops[a].link;
        if (a == b || (!out.reversals.empty() && out.reversals.back().link == link)) {
            continue;
        }
        require(hops[a].planned->service_index < hops[b].planned->service_index &&
                hops[b].replay.service_index < hops[a].replay.service_index,
                "inconsistent service indices");
        out.reversals.push_back({link, a, b});
    }
}

struct Latest {
    double first = 0, second = 0;
    void add(double value) {
        second = std::max(second, std::min(first, value));
        first = std::max(first, value);
    }
};

void trace_tasks(ScheduleDiagnostics& out, const ProcessorSet& ps, const SimulationPlan& plan,
                 const SimulationResult& replay, Causes& causes) {
    const auto n = replay.tasks.size();
    std::vector<Latest> latest(n);
    for (const auto& e : out.inputs) {
        latest[e.destination].add(e.arrival_s);
    }
    std::vector<bool> seen(n);
    std::vector<double> release(n);
    std::vector<std::size_t> stack;
    double end = 0;
    for (ProcessorId p = 0; p < ps.size(); ++p) {
        std::optional<TaskId> prev;
        for (const auto id : plan.execution_order[p]) {
            require(id < n && !seen[id] && plan.processor_for_task[id] == p, "invalid slot order");
            seen[id] = true;
            const auto& t = replay.tasks[id];
            if (prev) {
                release[id] = replay.tasks[*prev].finish_time_s;
                if (t.start_time_s == release[id]) {
                    causes[id].push_back(*prev);
                }
            }
            require(t.task_id == id && t.processor_id == p && t.state == TaskState::Completed &&
                    t.ready_time_s == latest[id].first &&
                    t.start_time_s == std::max(release[id], latest[id].first) &&
                    t.finish_time_s == detail::finish_time(t.start_time_s, t.execution_time_s),
                    "task timing or mapping does not match fixed replay");
            end = std::max(end, t.finish_time_s);
            if (t.finish_time_s == replay.makespan_s) {
                stack.push_back(id);
            }
            prev = id;
        }
    }
    require(end == replay.makespan_s && std::find(seen.begin(), seen.end(), false) == seen.end(),
            "incomplete slot order or incorrect makespan");

    std::size_t next = 0;
    for (auto& e : out.inputs) {
        const auto j = e.destination;
        const auto& times = latest[j];
        e.other_latest_s = e.arrival_s == times.first ? times.second : times.first;
        e.slot_release_s = release[j];
        const double bound = std::max(e.slot_release_s, e.other_latest_s);
        e.exposed_wait_s = std::min(e.wait_s, std::max(0.0, e.arrival_s - bound));
        // 同一输入的跳连续存储。零跳由生产任务直接交付。
        auto parent = e.source;
        while (next < out.hops.size() && out.hops[next].source == e.source &&
               out.hops[next].dependency_order == e.dependency_order) {
            parent = n + next++;
        }
        if (e.arrival_s == replay.tasks[j].start_time_s) {
            causes[j].push_back(parent);
        }
    }

    std::vector<bool> traced(causes.size());
    while (!stack.empty()) {
        const auto id = stack.back();
        stack.pop_back();
        if (!traced[id]) {
            traced[id] = true;
            stack.insert(stack.end(), causes[id].begin(), causes[id].end());
        }
    }
    for (auto& e : out.inputs) {
        e.on_finish_chain = traced[e.destination] &&
                            e.arrival_s == replay.tasks[e.destination].start_time_s;
    }
    for (std::size_t i = 0; i < out.hops.size(); ++i) {
        out.hops[i].on_finish_chain = traced[n + i];
    }
    traced.resize(n);
    out.tasks_on_finish_chain = std::move(traced);
}

ScheduleDiagnostics analyze(const Dag& dag, const ProcessorSet& ps, const NetworkTopology& net,
                            const SimulationPlan& plan, const SimulationResult& replay,
                            const TcaHeftResult* full) {
    const auto n = dag.tasks().size();
    require(plan.processor_for_task.size() == n && plan.execution_order.size() == ps.size() &&
            replay.tasks.size() == n && (!full || full->finish_times.size() == n),
            "expected complete fixed slot plan and matching task records");
    for (const auto& task : dag.tasks()) {
        const auto p = plan.processor_for_task[task.id];
        require(ps.contains(p) && ps.is_memory_feasible(p, task.memory_demand_mb) &&
                ps.execution_time(task, p) == replay.tasks[task.id].execution_time_s,
                "processor or execution time mismatch");
    }
    ScheduleDiagnostics out;
    align(dag, ps, net, plan, replay, full, out);
    Causes causes(n + out.hops.size());
    trace_links(out, n, causes, full != nullptr);
    trace_tasks(out, ps, plan, replay, causes);
    return out;
}

}  // namespace

ScheduleDiagnostics diagnose_full(const Dag& dag, const ProcessorSet& ps, const NetworkTopology& net,
                                  const TcaHeftResult& full, const SimulationResult& replay) {
    return analyze(dag, ps, net, full.plan, replay, &full);
}

ScheduleDiagnostics diagnose_replay(const Dag& dag, const ProcessorSet& ps, const NetworkTopology& net,
                                    const SimulationPlan& plan, const SimulationResult& replay) {
    return analyze(dag, ps, net, plan, replay, nullptr);
}

}  // namespace hcds
