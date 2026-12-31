#include "hcds/tca_heft_scheduler.h"

#include "hcds/interval_calendar.h"
#include "hcds/placement_controls.h"
#include "hcds/task_rank.h"
#include "placement_trial.h"
#include "pruning.h"
#include "route_safety.h"
#include "simulation_time.h"

#include <algorithm>
#include <map>
#include <optional>
#include <stdexcept>
#include <string>
#include <tuple>
#include <utility>

namespace hcds {
namespace {

using detail::Input;

std::vector<std::vector<Input>> collect_inputs(const Dag& dag) {
    std::vector<std::vector<Input>> inputs(dag.tasks().size());
    // 遍历源端保证前驱顺序与出边下标稳定，和重放使用同一依赖标识。
    for (TaskId from = 0; from < inputs.size(); ++from) {
        const auto& edges = dag.adjacency()[from];
        for (std::size_t k = 0; k < edges.size(); ++k) {
            inputs[edges[k].to].push_back({from, k, edges[k].data_size_bytes});
        }
    }
    return inputs;
}

using Calendars = std::vector<IntervalCalendar>;

// 前缀只读。每个候选只为自己触及的链路建立临时日历。
class LinkTrial {
public:
    explicit LinkTrial(const Calendars& committed) : committed_(committed) {}

    HopRecord reserve(LinkId id, double ready, double service) {
        if (service == 0) {
            return {id, ready, ready, 0};
        }
        auto& local = pending_[id];
        double lower = ready;
        for (;;) {
            const auto slot = committed_[id].find_earliest(lower, service);
            const auto [start, finish] = local.find_earliest(slot.first, service);
            if (start == slot.first) {
                local.insert(start, finish);
                return {id, start, finish, start - ready};
            }
            // 本轮临时预约把起点推迟了，新的区间可能又撞上已提交的预约。
            // 两次查询都只跳过不可行起点，重试时下界严格前进。
            lower = start;
        }
    }

private:
    const Calendars& committed_;
    std::map<LinkId, IntervalCalendar> pending_;
};

struct Candidate {
    ProcessorTrial timing;
    std::vector<TransferRecord> transfers;
};

// 只在当前候选的私有试排中使用。无等待的路径不可能突破已通过的无队列界。
struct StopCheck {
    ScreeningRecord& row;
    double predecessor_finish, duration, limit;
    std::size_t remaining = 0, processed = 0;

    bool loses(const IntervalCalendar& slot, double arrival, bool delayed) {
        ++processed;
        if (--remaining == 0 || !delayed || arrival <= predecessor_finish) return false;
        const auto bound = slot.find_earliest(arrival, duration).second;
        if (bound <= limit) return false;
        row.action = Screening::Partial;
        row.processed_hops = processed;
        row.partial_ready_s = arrival;
        row.partial_bound_s = bound;
        return true;
    }
};

// links 为空指针时使用无排队对照。两组均按相同的路径逐跳累加，
// 即使没有排队也保留相同的浮点加法次序。
std::optional<Candidate> try_placement(
    const Task& task, ProcessorId p, const std::vector<Input>& inputs,
    const ProcessorSet& processors, detail::PlanningRoutes& routes,
    const TcaHeftResult& prefix, const IntervalCalendar& processor,
    const Calendars* links, detail::BoundedPosition* prepared, StopCheck* stop) {
    const auto target = processors.get_processor(p).network_node_id;
    std::optional<LinkTrial> trial;
    if (links) {
        trial.emplace(*links);
    }
    double ready = 0;
    std::vector<TransferRecord> transfers;
    std::size_t routed = 0;
    for (const auto& input : inputs) {
        const ProcessorId from = prefix.plan.processor_for_task[input.source];
        double arrival = prefix.finish_times[input.source];
        if (from != p && input.bytes > 0) {
            const auto source = processors.get_processor(from).network_node_id;
            // SP 的下界已按同一前缀、消息和端点选路。完整试排复用路径，
            // 但必须从头预约，不能把无排队的预计时刻写入日历。
            auto route = prepared
                ? std::optional<Route>{std::move(prepared->inputs.at(routed++).route)}
                : routes.find(source, target, input.bytes);
            if (!route) {
                return std::nullopt;
            }
            std::vector<HopRecord> hops;
            bool delayed = false;
            for (const auto id : route->links) {
                if (routes.work) ++routes.work->trial_hops;
                const double service = routes.topology.get_link(id).service_time_s(input.bytes);
                if (trial) {
                    hops.push_back(trial->reserve(id, arrival, service));
                    if (stop) {
                        delayed = delayed || hops.back().start_time_s > arrival;
                        if (stop->loses(processor, hops.back().finish_time_s, delayed)) {
                            if (routes.work) routes.work->partial_hops += stop->processed;
                            return std::nullopt;  // 丢弃整个 LinkTrial
                        }
                    }
                    arrival = hops.back().finish_time_s;
                } else {
                    arrival = detail::finish_time(arrival, service);
                }
            }
            if (trial) {
                // 共享端点的不同处理器保留零跳记录，与模拟器一致。
                transfers.push_back({input.source, task.id, input.edge_index, input.bytes,
                                     std::move(route->nodes), std::move(route->links),
                                     std::move(hops)});
            }
        }
        ready = std::max(ready, arrival);
    }
    const auto [start, finish] = processor.find_earliest(ready, processors.execution_time(task, p));
    return Candidate{{p, ready, start, finish}, std::move(transfers)};
}

void commit(TaskId i, Candidate&& winner, Calendars& processors, Calendars& links,
            TcaHeftResult& result) {
    const auto& [p, ready, start, finish] = winner.timing;
    processors[p].insert(start, finish);
    for (auto& transfer : winner.transfers) {
        for (const auto& hop : transfer.hops) {
            links[hop.link_id].insert(hop.start_time_s, hop.finish_time_s);
        }
        result.reservations.push_back(std::move(transfer));
    }
    result.plan.processor_for_task[i] = p;
    result.plan.execution_order[p].push_back(i);
    result.data_ready_times[i] = ready;
    result.start_times[i] = start;
    result.finish_times[i] = finish;
    result.predicted_makespan = std::max(result.predicted_makespan, finish);
}

enum class Queueing { Ignore, Reserve };

struct PlacementStudy {
    PlacementRule rule;
    std::vector<PlacementDecision> decisions;
    std::optional<TaskId> force_local;
    bool observe_only = false;
};

struct Frontier {
    bool before_route, early_stop;
};

struct InitialPosition {
    ProcessorId processor;
    double duration, lower;
    bool certified;
};

// 四组共用同一访问顺序。没有安全证书时连插空下界也不求，按原试排检查可达性。
template<class Evaluate>
void visit_frontier(const Frontier& mode, const detail::RouteSafety& safety,
                    const Task& task, const std::vector<Input>& inputs, const ProcessorSet& ps,
                    detail::PlanningRoutes& routes, const TcaHeftResult& prefix,
                    const Calendars& slots, const Calendars& links, detail::PruningPass& pass,
                    const std::optional<Candidate>& best, Evaluate evaluate) {
    double finish = 0;
    for (const auto& x : inputs) finish = std::max(finish, prefix.finish_times[x.source]);
    std::vector<InitialPosition> order;
    order.reserve(ps.size());
    for (ProcessorId p = 0; p < ps.size(); ++p) {
        if (!ps.is_memory_feasible(p, task.memory_demand_mb)) continue;
        const auto w = ps.execution_time(task, p);
        const bool safe = safety.certified(prefix.predicted_makespan, w, inputs.size());
        const double lower = safe ? slots[p].find_earliest(finish, w).second : 0;
        order.push_back({p, w, lower, safe});
    }
    std::sort(order.begin(), order.end(), [](const auto& a, const auto& b) {
        return std::tie(a.lower, a.processor) < std::tie(b.lower, b.processor);
    });
    for (const auto& [p, duration, lower, safe] : order) {
        std::optional<double> upper;
        if (best) upper = best->timing.finish_time_s;
        if (!safe) {
            if (evaluate(p, nullptr)) {
                ++pass.counts.unsafe;
                pass.record({task.id, p, duration == 0 ? Screening::ZeroFallback
                                                       : Screening::NumericFallback, 0, upper});
            }
            continue;
        }
        if (mode.before_route && upper && lower > detail::up(*upper)) {
            ScreeningRecord row{task.id, p, Screening::BeforeRoute, lower, upper};
            row.initial_s = lower;
            row.certified = true;
            pass.record(row);
            continue;
        }
        auto pos = pass.prepare_one(p, duration, inputs, ps, routes, prefix, slots[p], true);
        if (!pos || pos->verify_unreachable) throw std::logic_error("invalid reachability certificate");
        auto row = pass.screen(task.id, *pos, upper, routes.topology, slots[p], links);
        row.initial_s = lower;
        row.certified = true;
        if (mode.early_stop && upper && row.action == Screening::Evaluated && !pos->inputs.empty()) {
            StopCheck stop{row, finish, duration, detail::up(*upper)};
            for (const auto& x : pos->inputs) stop.remaining += x.route.links.size();
            evaluate(p, &*pos, &stop);
        } else if (row.action != Screening::LowerBound && row.action != Screening::Capacity) {
            evaluate(p, &*pos);
        }
        pass.record(row);
    }
}

TcaHeftResult plan_tasks(const Dag& dag, const ProcessorSet& processors,
                         const NetworkTopology& topology, const StaticCommunicationCosts& costs,
                         Queueing queueing, PlacementStudy* study = nullptr,
                         detail::PruningPass* pruning = nullptr, bool topological = false,
                         PlanningOptions options = {}, const Frontier* frontier = nullptr) {
    validate_processor_network_mapping(processors, topology);
    detail::PlanningRoutes routes(topology, options.cache_routes, options.work);
    TcaHeftResult result;
    result.upward_ranks = compute_upward_ranks(dag, processors, costs);
    result.scheduling_order = topological ? dag.topological_order()
                                         : order_by_upward_ranks(dag, result.upward_ranks);
    const auto inputs = collect_inputs(dag);
    const auto n = inputs.size();
    result.plan.processor_for_task.resize(n);
    result.plan.execution_order.resize(processors.size());
    if (options.keep_trials) result.trials.resize(n);
    result.data_ready_times.resize(n);
    result.start_times.resize(n);
    result.finish_times.resize(n);
    Calendars slots(processors.size());
    const bool reserve = queueing == Queueing::Reserve;
    Calendars links(reserve ? topology.link_count() : 0);
    std::optional<detail::RouteSafety> safety;
    if (frontier) safety.emplace(dag, processors, topology);
    for (const TaskId i : result.scheduling_order) {
        const auto& task = dag.tasks()[i];
        std::optional<Candidate> best;
        auto evaluate = [&](ProcessorId p, detail::BoundedPosition* prepared, StopCheck* stop = nullptr) {
            auto candidate = try_placement(task, p, inputs[i], processors, routes,
                                           result, slots[p], reserve ? &links : nullptr, prepared, stop);
            if (!candidate) return false;
            ++result.completed_trials;
            if (options.keep_trials) result.trials[i].push_back(candidate->timing);
            // SP 会改变枚举顺序，打平时显式比较处理器 ID。
            if (!best || std::tie(candidate->timing.finish_time_s, p) <
                         std::tie(best->timing.finish_time_s, best->timing.processor_id)) {
                best = std::move(candidate);
            }
            return true;
        };
        if (frontier) {
            visit_frontier(*frontier, *safety, task, inputs[i], processors, routes, result,
                           slots, links, *pruning, best, evaluate);
        } else if (pruning) {
            auto positions = pruning->prepare(task, inputs[i], processors, routes, result, slots);
            for (auto& pos : positions) {
                const auto p = pos.processor;
                if (pos.verify_unreachable) {
                    evaluate(p, nullptr);
                    continue;
                }
                std::optional<double> upper;
                if (best) upper = best->timing.finish_time_s;
                const auto row = pruning->screen(i, pos, upper, topology, slots[p], links);
                pruning->record(row);
                if (pruning->shadow() || row.action == Screening::Evaluated || row.action == Screening::ZeroFallback ||
                    row.action == Screening::NumericFallback) {
                    evaluate(p, &pos);
                }
            }
        } else {
            for (ProcessorId p = 0; p < processors.size(); ++p) {
                if (processors.is_memory_feasible(p, task.memory_demand_mb)) evaluate(p, nullptr);
            }
        }
        if (pruning && options.keep_trials) {
            auto& tried = result.trials[i];
            std::sort(tried.begin(), tried.end(), [](const auto& a, const auto& b) {
                return a.processor_id < b.processor_id;
            });
        }
        // 秩计算已确保至少一台机器内存可行。其余不可行原因是输入不可达。
        if (!best) {
            throw std::domain_error("unreachable input on every memory-feasible processor for task " +
                                    std::to_string(i));
        }
        if (study && (!study->force_local || *study->force_local == i)) {
            auto decision = detail::assess_placement(dag, processors, topology, inputs, result,
                                                      i, best->timing, best->transfers, study->rule);
            if (study->force_local && !decision.comparison) {
                throw std::invalid_argument("no isolated placement pair for requested task");
            }
            if (!study->observe_only && (study->force_local || decision.reason == PlacementReason::Moved)) {
                // 只提交原始本地试排。X 的唯一输入来自同机，不新增传输。
                best = Candidate{decision.comparison->local.trial, {}};
            }
            study->decisions.push_back(std::move(decision));
        }
        commit(i, std::move(*best), slots, links, result);
    }
    // 插空后实际槽序可能与放置顺序不同。同刻零工作量任务保留拓扑先后。
    for (auto& order : result.plan.execution_order) {
        std::stable_sort(order.begin(), order.end(), [&](TaskId a, TaskId b) {
            return std::tie(result.start_times[a], result.finish_times[a]) <
                   std::tie(result.start_times[b], result.finish_times[b]);
        });
    }
    return result;
}

}  // namespace

double detail::probe_trial(const Task& task, const std::vector<Input>& inputs, const ProcessorSet& ps,
                           PlanningRoutes& routes, const TcaHeftResult& prefix,
                           const IntervalCalendar& slot, const std::vector<IntervalCalendar>& links,
                           BoundedPosition& prepared) {
    return try_placement(task, prepared.processor, inputs, ps, routes, prefix, slot, &links,
                         &prepared, nullptr).value().timing.finish_time_s;
}

TcaHeftResult TopologyNoQueueScheduler::schedule(
    const Dag& dag, const ProcessorSet& processors, const NetworkTopology& topology,
    const StaticCommunicationCosts& rank_costs) const {
    return plan_tasks(dag, processors, topology, rank_costs, Queueing::Ignore);
}

TcaHeftResult FullTcaHeftScheduler::schedule(
    const Dag& dag, const ProcessorSet& processors, const NetworkTopology& topology,
    const StaticCommunicationCosts& rank_costs, PlanningOptions options) const {
    return plan_tasks(dag, processors, topology, rank_costs, Queueing::Reserve,
                      nullptr, nullptr, false, options);
}

SpTcaHeftResult SpTcaHeftScheduler::schedule(
    const Dag& dag, const ProcessorSet& ps, const NetworkTopology& net,
    const StaticCommunicationCosts& costs, PruningLevel level, bool record_audit,
    PlanningOptions options) const {
    if (level == PruningLevel::Disabled) {
        auto full = FullTcaHeftScheduler{}.schedule(dag, ps, net, costs, options);
        PruningCounts counts;
        counts.feasible = counts.evaluated = full.completed_trials;
        return {std::move(full), counts, {}};
    }
    detail::PruningPass pass(level, record_audit, net.link_count(), options.work);
    auto plan = plan_tasks(dag, ps, net, costs, Queueing::Reserve, nullptr, &pass, false, options);
    if (options.work) {
        // 即使没有候选进入窗口检查，链路桶本身也占用空间。
        options.work->peak_bytes = std::max(options.work->peak_bytes, pass.bucket_bytes());
    }
    return {std::move(plan), pass.counts, std::move(pass.audit)};
}

SpTcaHeftResult FrontierScheduler::schedule(
    const Dag& dag, const ProcessorSet& ps, const NetworkTopology& net,
    const StaticCommunicationCosts& costs, bool before_route, bool early_stop, bool record_audit,
    PlanningOptions options) const {
    const Frontier mode{before_route, early_stop};
    detail::PruningPass pass(PruningLevel::Capacity, record_audit, net.link_count());
    auto plan = plan_tasks(dag, ps, net, costs, Queueing::Reserve, nullptr, &pass, false, options, &mode);
    return {std::move(plan), pass.counts, std::move(pass.audit)};
}

JointPlacementResult JointPlacementScheduler::schedule(
    const Dag& dag, const ProcessorSet& ps, const NetworkTopology& net,
    const StaticCommunicationCosts& costs, PlacementRule rule) const {
    if (rule == PlacementRule::Disabled) {
        return {FullTcaHeftScheduler{}.schedule(dag, ps, net, costs), {}};
    }
    PlacementStudy study{rule, {}, std::nullopt};
    study.decisions.reserve(dag.tasks().size());
    auto plan = plan_tasks(dag, ps, net, costs, Queueing::Reserve, &study);
    return {std::move(plan), std::move(study.decisions)};
}

TcaHeftResult full_topological_control(const Dag& dag, const ProcessorSet& ps,
                                         const NetworkTopology& net, const StaticCommunicationCosts& costs) {
    return plan_tasks(dag, ps, net, costs, Queueing::Reserve, nullptr, nullptr, true);
}

JointPlacementResult inspect_full_prefixes(const Dag& dag, const ProcessorSet& ps,
                                          const NetworkTopology& net, const StaticCommunicationCosts& costs,
                                          PlacementRule rule) {
    if (rule == PlacementRule::Disabled) throw std::invalid_argument("no decision rule to inspect");
    PlacementStudy study{rule, {}, std::nullopt, true};
    auto plan = plan_tasks(dag, ps, net, costs, Queueing::Reserve, &study);
    return {std::move(plan), std::move(study.decisions)};
}

TcaHeftResult local_placement_control(const Dag& dag, const ProcessorSet& ps,
                                      const NetworkTopology& net,
                                      const StaticCommunicationCosts& costs, TaskId task) {
    if (task >= dag.tasks().size()) throw std::out_of_range("unknown control task");
    PlacementStudy study{PlacementRule::Joint, {}, task};
    return plan_tasks(dag, ps, net, costs, Queueing::Reserve, &study);
}

}  // namespace hcds
