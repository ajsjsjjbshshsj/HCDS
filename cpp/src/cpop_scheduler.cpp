#include "hcds/cpop_scheduler.h"

#include "hcds/interval_calendar.h"
#include "simulation_time.h"

#include <algorithm>
#include <cmath>
#include <queue>
#include <stdexcept>
#include <tuple>

namespace hcds {
namespace {

struct Input {
    TaskId from;
    double bytes;
};

using Inputs = std::vector<std::vector<Input>>;

// Fig. 5, steps 1–4. Downward rank excludes the task's own computation.
Inputs compute_ranks(const Dag& dag, const std::vector<double>& means,
                     const StaticCommunicationCosts& comm, CpopResult& result) {
    const auto order = dag.topological_order();
    Inputs inputs(order.size());
    result.upward_ranks.resize(order.size());
    result.downward_ranks.resize(order.size());
    result.priorities.resize(order.size());

    for (auto it = order.rbegin(); it != order.rend(); ++it) {
        const TaskId i = *it;
        double tail = 0;
        for (const auto& edge : dag.adjacency()[i]) {
            const double c = comm.average_cost(edge.data_size_bytes);
            tail = std::max(tail, detail::add_time(c, result.upward_ranks[edge.to]));
            inputs[edge.to].push_back({i, edge.data_size_bytes});
        }
        result.upward_ranks[i] = detail::add_time(means[i], tail);
    }
    for (const TaskId i : order) {
        double prefix = 0;
        for (const auto& input : inputs[i]) {
            const double end = detail::add_time(result.downward_ranks[input.from],
                                                means[input.from]);
            prefix = std::max(prefix, detail::add_time(end, comm.average_cost(input.bytes)));
        }
        result.downward_ranks[i] = prefix;
        result.priorities[i] = detail::add_time(prefix, result.upward_ranks[i]);
    }
    return inputs;
}

// Fig. 5, steps 5–12. On a critical prefix, each edge attaining the upward
// recurrence leads to a maximum-priority successor. Reuse that local order
// before comparing rank sums: a shortcut to a later critical vertex can have
// a slightly larger rounded sum without extending the critical path.
std::vector<TaskId> select_path(const Dag& dag, const Inputs& inputs,
                                const StaticCommunicationCosts& comm, const CpopResult& result) {
    const auto& priority = result.priorities;
    std::optional<TaskId> root;
    for (TaskId i = 0; i < inputs.size(); ++i) {
        if (inputs[i].empty() && (!root || priority[i] > priority[*root])) {
            root = i;  // Zero-cost virtual entry visits real roots in TaskId order.
        }
    }
    std::vector<TaskId> path;
    if (!root) {
        return path;
    }
    path.push_back(*root);
    const auto continuation = [&](const Edge& edge) {
        return detail::add_time(comm.average_cost(edge.data_size_bytes),
                                result.upward_ranks[edge.to]);
    };
    while (!dag.adjacency()[path.back()].empty()) {
        const auto& children = dag.adjacency()[path.back()];
        const auto next = std::max_element(children.begin(), children.end(),
            [&](const Edge& a, const Edge& b) {
                const double left = continuation(a);
                const double right = continuation(b);
                if (left != right) {
                    return left < right;
                }
                return priority[a.to] < priority[b.to];
            });
        path.push_back(next->to);
    }
    return path;
}

// Fig. 5, step 13. A path must fit on the same processor task by task.
template<class Duration>
ProcessorId select_critical_processor(const std::vector<TaskId>& path, std::size_t count,
                                      const Duration& duration) {
    std::optional<ProcessorId> best;
    double minimum = 0;
    for (ProcessorId p = 0; p < count; ++p) {
        double total = 0;
        bool feasible = true;
        for (const TaskId i : path) {
            const auto seconds = duration(i, p);
            if (!seconds) {
                feasible = false;
                break;
            }
            total = detail::add_time(total, *seconds);
        }
        if (feasible && (!best || total < minimum)) {
            best = p;
            minimum = total;
        }
    }
    if (!best) {
        throw std::domain_error("no common processor for CPOP critical path");
    }
    return *best;
}

struct Placement {
    ProcessorId processor;
    double start;
    double finish;
};

template<class Duration>
Placement place(TaskId i, bool critical, const std::vector<Input>& inputs,
                const CpopResult& result, const std::vector<IntervalCalendar>& calendars,
                const StaticCommunicationCosts& comm, const Duration& duration) {
    std::optional<Placement> best;
    const ProcessorId first = critical ? *result.critical_processor : 0;
    const ProcessorId end = critical ? first + 1 : calendars.size();
    for (ProcessorId p = first; p < end; ++p) {
        const auto seconds = duration(i, p);
        if (!seconds) {
            continue;
        }
        double ready = 0;
        for (const auto& input : inputs) {
            const auto source = result.plan.processor_for_task[input.from];
            const double transfer = comm.cost(source, p, input.bytes);
            ready = std::max(ready, detail::add_time(result.finish_times[input.from], transfer));
        }
        const auto [est, eft] = calendars[p].find_earliest(ready, *seconds);
        if (!best || eft < best->finish) {
            best = Placement{p, est, eft};
        }
    }
    if (!best) {
        throw std::domain_error("no feasible processor for CPOP task");
    }
    return *best;
}

template<class Duration>
CpopResult schedule_impl(const Dag& dag, const StaticCommunicationCosts& comm,
                         const std::vector<double>& means, const Duration& duration) {
    const auto n = dag.tasks().size();
    const auto count = comm.processor_count();
    CpopResult result;
    result.plan.execution_order.resize(count);
    if (n == 0) {
        return result;
    }
    const auto inputs = compute_ranks(dag, means, comm, result);
    result.critical_path = select_path(dag, inputs, comm, result);
    result.critical_processor = select_critical_processor(result.critical_path, count, duration);
    std::vector<bool> critical(n);
    for (const TaskId i : result.critical_path) {
        critical[i] = true;
    }

    // Fig. 5, steps 14–22. Readiness here means every parent has a placement.
    // An unscheduled join can have higher priority than one of its parents.
    const auto lower = [&](TaskId a, TaskId b) {
        if (result.priorities[a] != result.priorities[b]) {
            return result.priorities[a] < result.priorities[b];
        }
        return a > b;
    };
    std::priority_queue<TaskId, std::vector<TaskId>, decltype(lower)> ready(lower);
    std::vector<std::size_t> remaining(n);
    for (TaskId i = 0; i < n; ++i) {
        remaining[i] = inputs[i].size();
        if (remaining[i] == 0) {
            ready.push(i);
        }
    }

    std::vector<IntervalCalendar> calendars(count);
    result.plan.processor_for_task.resize(n);
    result.start_times.resize(n);
    result.finish_times.resize(n);
    result.scheduling_order.reserve(n);
    while (!ready.empty()) {
        const TaskId i = ready.top();
        ready.pop();
        const auto [p, start, finish] =
            place(i, critical[i], inputs[i], result, calendars, comm, duration);
        calendars[p].insert(start, finish);
        result.scheduling_order.push_back(i);
        result.plan.processor_for_task[i] = p;
        result.plan.execution_order[p].push_back(i);
        result.start_times[i] = start;
        result.finish_times[i] = finish;
        result.predicted_makespan = std::max(result.predicted_makespan, finish);
        for (const auto& edge : dag.adjacency()[i]) {
            if (--remaining[edge.to] == 0) {
                ready.push(edge.to);
            }
        }
    }
    // Insertion changes slot order. Preserve placement order for tied zero-work tasks.
    for (auto& slot : result.plan.execution_order) {
        std::stable_sort(slot.begin(), slot.end(), [&](TaskId a, TaskId b) {
            return std::tie(result.start_times[a], result.finish_times[a]) <
                   std::tie(result.start_times[b], result.finish_times[b]);
        });
    }
    return result;
}

}  // namespace

CpopResult CpopScheduler::schedule(const Dag& dag, const ProcessorSet& processors,
                                   const StaticCommunicationCosts& communication) const {
    if (communication.processor_count() != processors.size()) {
        throw std::invalid_argument("communication matrix size must match processor count");
    }
    std::vector<double> means;
    means.reserve(dag.tasks().size());
    for (const auto& task : dag.tasks()) {
        means.push_back(average_computation_cost(task, processors));
    }
    return schedule_impl(dag, communication, means,
        [&](TaskId i, ProcessorId p) -> std::optional<double> {
            const auto& task = dag.tasks()[i];
            if (!processors.is_memory_feasible(p, task.memory_demand_mb)) {
                return std::nullopt;
            }
            return processors.execution_time(task, p);
        });
}

CpopResult CpopScheduler::schedule_with_costs(
    const Dag& dag, const std::vector<std::vector<double>>& execution_times,
    const StaticCommunicationCosts& communication) const {
    if (execution_times.size() != dag.tasks().size()) {
        throw std::invalid_argument("expected one computation cost row per task");
    }
    std::vector<double> means;
    means.reserve(execution_times.size());
    for (const auto& row : execution_times) {
        if (row.size() != communication.processor_count()) {
            throw std::invalid_argument("expected one computation cost per processor");
        }
        double mean = 0;
        for (ProcessorId p = 0; p < row.size(); ++p) {
            if (!std::isfinite(row[p]) || row[p] < 0) {
                throw std::invalid_argument("computation times must be finite and nonnegative");
            }
            mean += (row[p] - mean) / static_cast<double>(p + 1);
        }
        means.push_back(mean);
    }
    return schedule_impl(dag, communication, means,
        [&](TaskId i, ProcessorId p) -> std::optional<double> { return execution_times[i][p]; });
}

}  // namespace hcds
