#pragma once

#include "step82_audit.h"
#include "route_safety.h"

namespace step83 {

inline constexpr const char* position_header =
    "case,method,prefix,task,processor,visit,winner,action,checks,incumbent_s,initial_s,certified,"
    "lower_s,eft_s,indegree,routes,hops,processed_hops,partial_ready_s,partial_bound_s,"
    "proof_link,latest_start_s,window_start_s,window_end_s,demand_s,available_s";

namespace audit {
using namespace hcds;
using step82::audit::Inputs;
using step82::audit::Prefix;
using step82::audit::Work;
using test::check;

// 和调度器分开复算。把访问过的链路日历按值复制，直接向副本插入临时区间，
// 检查是否在第一次严格判败时停止。最后一跳已经没有可省工作，保留完整试排。
inline void verify_stop(const step45::Case& c, const TcaHeftResult& full, const Prefix& prefix,
                        const Inputs& inputs, double f, double duration, const ScreeningRecord& row,
                        std::size_t hops) {
    std::map<LinkId, IntervalCalendar> local;
    const auto p = row.processor;
    const auto to = c.ps.get_processor(p).network_node_id;
    std::size_t processed = 0;
    for (const auto& [source, bytes] : inputs) {
        const auto from = full.plan.processor_for_task[source];
        if (from == p || bytes == 0) continue;
        const auto route = c.net.find_route(c.ps.get_processor(from).network_node_id, to, bytes);
        check(route.has_value(), "partial trial contains unreachable input");
        double arrival = full.finish_times[source];
        for (auto link : route->links) {
            auto& calendar = local.try_emplace(link, prefix.links.at(link)).first->second;
            const auto [start, end] = calendar.find_earliest(arrival, c.net.get_link(link).service_time_s(bytes));
            calendar.insert(start, end);
            arrival = end;
            const auto ready = std::max(f, end);
            const auto bound = prefix.slots[p].find_earliest(ready, duration).second;
            if (++processed < hops && bound > std::nextafter(*row.incumbent_s, test::inf)) {
                check(row.action == Screening::Partial && row.processed_hops == processed &&
                      row.partial_ready_s == ready && row.partial_bound_s == bound,
                      "missed or incorrect first strict stop");
                return;
            }
        }
    }
    check(row.action == Screening::Evaluated, "partial bound not justified by executed hops");
}

inline void verify_checks(const step45::Case& c, const TcaHeftResult& full, const Prefix& prefix,
                          const Inputs& inputs, double f, double duration, const ScreeningRecord& row,
                          const Work& w, const std::string& method, double eft) {
    const auto action = row.action;
    const bool pre = action == Screening::BeforeRoute, stop = action == Screening::Partial;
    const bool capacity = action == Screening::Capacity;
    check(row.proof.has_value() == capacity && action != Screening::SlotDeadline, "unexpected capacity label");
    if (!stop) {
        check(!row.processed_hops && !row.partial_ready_s && !row.partial_bound_s, "spurious partial record");
    }
    const bool before = (method == "pre" || method == "both") && row.certified && row.incumbent_s &&
                        row.initial_s > std::nextafter(*row.incumbent_s, test::inf);
    check(pre == before, "incorrect before-route decision");
    if (!row.certified) {
        check(action == (duration == 0 ? Screening::ZeroFallback : Screening::NumericFallback) &&
              !row.checks && row.lower_bound_s == 0, "uncertified position must fall back");
        return;
    }
    if (pre) {
        check(!row.checks && row.lower_bound_s == row.initial_s, "unexpected post-route check");
        return;
    }
    check(row.initial_s <= row.lower_bound_s && action != Screening::ZeroFallback &&
          !(action == Screening::NumericFallback && !row.checks),
          "missing post-route bound on certified position");
    step82::audit::verify_checks(row, w, duration, prefix, "capacity");
    if (row.checks == 1 && action != Screening::LowerBound) {
        const auto u = row.incumbent_s.value();
        check((action == Screening::NumericFallback) ==
              (row.lower_bound_s > u || !std::isfinite(std::nextafter(u, test::inf))),
              "incorrect neighboring-float fallback");
    }
    if (capacity) {
        const auto& proof = *row.proof;
        check(proof.demand_lower_s > proof.available_upper_s &&
              proof.window_end_s <= proof.latest_start_upper_s &&
              proof.latest_start_upper_s <= *row.incumbent_s, "non-strict capacity cut");
    }
    const bool enabled = (method == "stop" || method == "both") && row.incumbent_s &&
                         row.checks == 2 && w.hops > 1;
    if (stop) {
        check(enabled && row.processed_hops > 0 && row.processed_hops < w.hops, "invalid stop point");
    }
    if (stop || (enabled && action == Screening::Evaluated && eft > std::nextafter(*row.incumbent_s, test::inf))) {
        verify_stop(c, full, prefix, inputs, f, duration, row, w.hops);
    }
}

inline auto breakdown(const PruningCounts& n) {
    return std::tie(n.feasible, n.evaluated, n.by_pre, n.by_lower_bound, n.by_capacity, n.by_slot,
                    n.by_stop, n.unsafe, n.numeric_fallback, n.zero_fallback);
}

}  // namespace audit

inline void audit_positions(std::ostream& csv, const step45::Case& c, const hcds::TcaHeftResult& full,
                            const hcds::SimulationResult& base, const hcds::SpTcaHeftResult& audited,
                            const hcds::SimulationResult& sim, const std::string& method) {
    using namespace hcds;
    using test::check;
    check(method == "basis" || method == "pre" || method == "stop" || method == "both",
          "unknown Step 8.3 method");
    test::identical_commits_and_replay(full, base, audited.schedule, sim);
    check(full.trials.size() == c.dag.tasks().size() && full.scheduling_order.size() == full.trials.size() &&
          audited.audit.size() == test::trial_count(full) && full.completed_trials == audited.audit.size() &&
          audited.schedule.completed_trials == test::trial_count(audited.schedule), "wrong trial counts");

    std::vector<audit::Inputs> incoming(full.trials.size());
    for (const auto& t : c.dag.tasks()) {
        for (const auto& e : c.dag.adjacency()[t.id]) incoming[e.to].emplace_back(t.id, e.data_size_bytes);
    }
    csv << std::setprecision(std::numeric_limits<double>::max_digits10);
    audit::Prefix prefix(c);
    const detail::RouteSafety safety(c.dag, c.ps, c.net);
    double makespan = 0;
    PruningCounts counts;
    for (std::size_t i = 0; i < full.scheduling_order.size(); ++i) {
        const auto task = full.scheduling_order[i];
        const auto& inputs = incoming.at(task);
        const auto& node = c.dag.tasks()[task];
        const auto winner = full.plan.processor_for_task[task];
        double f = 0;
        for (const auto& input : inputs) f = std::max(f, full.finish_times[input.first]);
        auto start = [&](ProcessorId p) {
            csv << c.name << ',' << method << ',' << i << ',' << task << ',' << p << ',';
        };
        auto index = [&](const TcaHeftResult& plan) {
            std::vector<const ProcessorTrial*> by_id(c.ps.size(), nullptr);
            for (const auto& t : plan.trials[task]) {
                check(!by_id.at(t.processor_id) && c.ps.is_memory_feasible(t.processor_id, node.memory_demand_mb),
                      "duplicate or memory-infeasible trial");
                by_id[t.processor_id] = &t;
            }
            return by_id;
        };
        const auto all = index(full), kept = index(audited.schedule);
        const ProcessorTrial* best = nullptr;
        std::pair<double, ProcessorId> previous{};
        for (std::size_t j = 0; j < full.trials[task].size(); ++j) {
            const auto& row = audited.audit.at(counts.feasible++);
            const auto p = row.processor;
            const auto ref = all.at(p);
            const auto key = std::make_pair(row.initial_s, p);
            check(row.task == task && ref && (j == 0 || previous < key), "invalid L0 visit order");
            previous = key;
            const double duration = c.ps.execution_time(node, p);
            const bool certified = safety.certified(makespan, duration, inputs.size());
            const auto initial = certified ? prefix.slots[p].find_earliest(f, duration).second : 0;
            std::optional<double> upper;
            if (best) upper = best->finish_time_s;
            check(row.incumbent_s == upper && row.certified == certified && row.initial_s == initial &&
                  row.lower_bound_s <= ref->finish_time_s && row.partial_bound_s <= ref->finish_time_s,
                  "wrong incumbent, certification or bound");
            const auto work = step82::audit::inspect(c, inputs, p, full, prefix, &row);
            check(work.has_value(), "unreachable Full trial");
            audit::verify_checks(c, full, prefix, inputs, f, duration, row, *work, method, ref->finish_time_s);

            const auto a = row.action;
            const bool tried = a == Screening::Evaluated || a == Screening::ZeroFallback ||
                               a == Screening::NumericFallback;
            check(tried == bool(kept[p]), "retained trial and audit disagree");
            if (tried) {
                check(test::trial_key(*ref) == test::trial_key(*kept[p]), "retained trial differs from Full");
                if (!best || std::tie(ref->finish_time_s, p) < std::tie(best->finish_time_s, best->processor_id)) {
                    best = ref;
                }
                ++counts.evaluated;
                counts.unsafe += !certified;
                counts.zero_fallback += a == Screening::ZeroFallback;
                counts.numeric_fallback += a == Screening::NumericFallback;
            } else {
                check(upper && ref->finish_time_s > *upper, "pruned winner or tie");
                counts.by_pre += a == Screening::BeforeRoute;
                counts.by_lower_bound += a == Screening::LowerBound;
                counts.by_capacity += a == Screening::Capacity;
                counts.by_stop += a == Screening::Partial;
            }

            start(p);
            csv << j << ',' << winner << ',' << step82::audit::action_name(a) << ','
                << std::string("LC", row.checks) << ',';
            if (upper) csv << *upper;
            csv << ',' << initial << ',' << int(certified) << ',' << row.lower_bound_s << ',' << ref->finish_time_s
                << ',' << inputs.size() << ',' << work->routes << ',' << work->hops << ',' << row.processed_hops
                << ',' << row.partial_ready_s << ',' << row.partial_bound_s;
            if (row.proof) {
                const auto& proof = *row.proof;
                csv << ',' << proof.link << ',' << proof.latest_start_upper_s << ',' << proof.window_start_s
                    << ',' << proof.window_end_s << ',' << proof.demand_lower_s << ',' << proof.available_upper_s;
            } else csv << ",,,,,,";
            csv << '\n';
        }
        check(best && test::trial_key(*best) == std::tie(winner, full.data_ready_times[task],
              full.start_times[task], full.finish_times[task]), "wrong winner or committed computation");
        for (ProcessorId p = 0; p < all.size(); ++p) {
            if (all[p]) continue;
            const bool memory = !c.ps.is_memory_feasible(p, node.memory_demand_mb);
            check(!kept[p] && (memory || !step82::audit::inspect(c, inputs, p, full, prefix, nullptr)),
                  "Full and candidate feasibility disagree");
            start(p);
            csv << ',' << winner << ',' << (memory ? "memory" : "unreachable") << ",,,,,,,"
                << inputs.size() << ",,,,,,,,,,,\n";
        }
        prefix.commit(full, task);
        makespan = std::max(makespan, best->finish_time_s);
    }
    check(prefix.transfer == full.reservations.size(), "invalid reservation commit order");
    check(audit::breakdown(counts) == audit::breakdown(audited.counts), "wrong pruning breakdown");
    check(csv.good(), "failed to write Step 8.3 audit");
}

}  // namespace step83
