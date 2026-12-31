#pragma once

#include "hcds/interval_calendar.h"
#include "step45_cases.h"
#include "verify_pruning.h"

#include <cmath>
#include <iomanip>
#include <limits>
#include <map>
#include <ostream>
#include <string>
#include <vector>

namespace step82 {

inline constexpr const char* position_header =
    "case,method,prefix,task,processor,visit,winner,action,checks,incumbent_s,lower_s,eft_s,"
    "indegree,routes,hops,shared_links,deadlines,old_upstream,proof_link,latest_start_s,"
    "window_start_s,window_end_s,demand_s,available_s";

namespace audit {
using namespace hcds;
using test::check;

inline const char* action_name(Screening action) {
    switch (action) {
    case Screening::Evaluated: return "evaluated";
    case Screening::ZeroFallback: return "zero";
    case Screening::NumericFallback: return "numeric";
    case Screening::LowerBound: return "lower";
    case Screening::Capacity: return "capacity";
    case Screening::SlotDeadline: return "slot";
    case Screening::BeforeRoute: return "pre";
    case Screening::Partial: return "stop";
    }
    throw std::runtime_error("unknown screening action");
}

struct Prefix {
    std::vector<IntervalCalendar> slots, links;
    std::vector<bool> used;
    std::size_t transfer = 0;

    explicit Prefix(const step45::Case& c)
        : slots(c.ps.size()), links(c.net.link_count()), used(links.size()) {}

    void commit(const TcaHeftResult& full, TaskId task) {
        slots.at(full.plan.processor_for_task[task]).insert(full.start_times[task], full.finish_times[task]);
        while (transfer < full.reservations.size()) {
            const auto& tx = full.reservations[transfer];
            if (tx.destination_task_id != task) break;
            for (const auto& h : tx.hops) {
                links.at(h.link_id).insert(h.start_time_s, h.finish_time_s);
                if (h.start_time_s < h.finish_time_s) used[h.link_id] = true;
            }
            ++transfer;
        }
    }
};

struct Hop {
    LinkId link;
    double release, service;
};
struct Work {
    std::size_t routes = 0, hops = 0, shared = 0;
    bool multiple = false, upstream = false;
    double ready = 0;
    // 只保留有证明的链路的累积量，在审计阶段重新计算。
    double begin = test::inf, end = 0, demand = 0;
};
using Inputs = std::vector<std::pair<TaskId, double>>;

inline double latest(double end, double duration) {
    return std::min(end, std::nextafter(std::nextafter(end, test::inf) - duration, test::inf));
}

// 从原 Full 计划的已排前驱重新寻路。后缀服务量只用于诊断截止类型，
// 不对已经舍入的两个绝对时刻做差，也不把分类结果交给调度器。
inline std::optional<Work> inspect(const step45::Case& c, const Inputs& inputs, ProcessorId p,
                                   const TcaHeftResult& full, const Prefix& prefix,
                                   const ScreeningRecord* row) {
    Work w;
    std::map<LinkId, std::pair<double, unsigned>> uses;
    const auto target = c.ps.get_processor(p).network_node_id;
    for (const auto& [source, bytes] : inputs) {
        double ready = full.finish_times[source];
        const auto from = full.plan.processor_for_task[source];
        if (from != p && bytes > 0) {
            const auto route = c.net.find_route(c.ps.get_processor(from).network_node_id, target, bytes);
            if (!route) return std::nullopt;
            ++w.routes;
            std::vector<Hop> path;
            for (const auto link : route->links) {
                const double service = c.net.get_link(link).service_time_s(bytes);
                path.push_back({link, ready, service});
                ready += service;
            }
            w.hops += path.size();
            double suffix = 0;
            double end = row && row->proof ? row->proof->latest_start_upper_s : 0;
            for (auto it = path.rbegin(); it != path.rend(); ++it) {
                auto& use = uses[it->link];
                if (use.second == 0) use.first = suffix;
                if (++use.second == 2) ++w.shared;
                if (suffix != use.first) w.multiple = true;
                if (it != path.rbegin() && prefix.used[it->link]) w.upstream = true;
                suffix += it->service;
                if (row && row->proof) {
                    if (it->link == row->proof->link) {
                        const auto upper = row->incumbent_s.value();
                        const double step = std::nextafter(upper, test::inf) - upper;
                        const double demand = std::nextafter(it->service - step, 0.0);
                        w.begin = std::min(w.begin, it->release);
                        w.end = std::max(w.end, end);
                        w.demand = std::nextafter(w.demand + demand, 0.0);
                    }
                    end = latest(end, it->service);
                }
            }
        }
        w.ready = std::max(w.ready, ready);
    }
    return w;
}

inline void verify_checks(const ScreeningRecord& row, const Work& w, double duration,
                          const Prefix& prefix, const std::string& method) {
    const auto& slot = prefix.slots.at(row.processor);
    const auto action = row.action;
    const bool fallback = action == Screening::NumericFallback || action == Screening::ZeroFallback;
    if (!fallback || row.checks) {
        check(row.lower_bound_s == slot.find_earliest(w.ready, duration).second, "unexpected lower bound");
    }
    const bool bound = row.incumbent_s && method != "ordered" && !(fallback && !row.checks);
    check((row.checks > 0) == bound && row.checks <= 4, "wrong lower check");
    if (!bound) {
        check(action == Screening::Evaluated || fallback, "cut without check");
        return;
    }
    const double u = *row.incumbent_s;
    const double next = std::nextafter(u, test::inf);
    check((action == Screening::LowerBound) == (row.lower_bound_s > next), "wrong strict lower cut");
    const bool capacity = (method == "capacity" || method == "slot") && w.routes &&
                          row.lower_bound_s <= u && std::isfinite(next);
    check((row.checks >= 2) == capacity, "wrong capacity check");
    if (!capacity) {
        check(!row.proof, "capacity proof without check");
        return;
    }
    const bool gap = method == "slot" && action != Screening::Capacity && !(fallback && row.checks == 2);
    check((row.checks >= 3) == gap, "wrong slot check");
    const double loose = latest(u, duration);
    const auto tight = gap ? slot.latest_start_upper(u, duration) : std::nullopt;
    check((row.checks == 4) == (tight && *tight < loose), "wrong tight window check");
    if (row.proof) {
        const auto& proof = *row.proof;
        check((action == Screening::SlotDeadline) == (row.checks == 4) &&
              proof.latest_start_upper_s == (row.checks == 4 ? tight.value() : loose) &&
              w.begin == proof.window_start_s && w.end == proof.window_end_s &&
              w.demand == proof.demand_lower_s &&
              prefix.links.at(proof.link).free_time_upper(w.begin, w.end) == proof.available_upper_s,
              "window evidence differs from Full prefix");
    }
}

}  // namespace audit

inline void audit_positions(std::ostream& csv, const step45::Case& c, const hcds::TcaHeftResult& full,
                            const hcds::SimulationResult& base, const hcds::SpTcaHeftResult& audited,
                            const hcds::SimulationResult& sim, const std::string& method) {
    using test::check;
    check(method == "ordered" || method == "lower" || method == "capacity" || method == "slot",
          "unknown Step 8.2 method");
    // 原核验器按实际访问顺序重建 U，核对排除严格性、每一步提交和完整重放。
    test::verify_pruning(full, base, audited, sim);
    std::vector<audit::Inputs> incoming(c.dag.tasks().size());
    for (const auto& t : c.dag.tasks()) {
        for (const auto& e : c.dag.adjacency()[t.id]) incoming[e.to].emplace_back(t.id, e.data_size_bytes);
    }
    csv << std::setprecision(std::numeric_limits<double>::max_digits10);
    audit::Prefix prefix(c);
    std::size_t cursor = 0;
    for (std::size_t i = 0; i < full.scheduling_order.size(); ++i) {
        const auto task = full.scheduling_order[i];
        const auto& inputs = incoming[task];
        const auto& node = c.dag.tasks()[task];
        const auto winner = full.plan.processor_for_task[task];
        std::vector<const hcds::ProcessorTrial*> trials(c.ps.size(), nullptr);
        const hcds::ProcessorTrial* best = nullptr;
        for (const auto& t : full.trials[task]) {
            check(!trials.at(t.processor_id) && c.ps.is_memory_feasible(t.processor_id, node.memory_demand_mb),
                  "duplicate or memory-infeasible Full trial");
            trials[t.processor_id] = &t;
            if (!best || std::tie(t.finish_time_s, t.processor_id) <
                         std::tie(best->finish_time_s, best->processor_id)) best = &t;
        }
        check(best && test::trial_key(*best) == std::tie(winner, full.data_ready_times[task],
              full.start_times[task], full.finish_times[task]), "wrong winner or committed computation");
        auto start = [&](hcds::ProcessorId p) {
            csv << c.name << ',' << method << ',' << i << ',' << task << ',' << p << ',';
        };
        for (std::size_t j = 0; j < full.trials[task].size(); ++j) {
            const auto& row = audited.audit.at(cursor++);
            const auto p = row.processor;
            const auto work = audit::inspect(c, inputs, p, full, prefix, &row);
            check(work.has_value(), "unreachable Full trial");
            audit::verify_checks(row, *work, c.ps.execution_time(node, p), prefix, method);
            start(p);
            csv << j << ',' << winner << ',' << audit::action_name(row.action) << ','
                << std::string("LCST", row.checks) << ',';
            if (row.incumbent_s) csv << *row.incumbent_s;
            csv << ',' << row.lower_bound_s << ',' << trials.at(p)->finish_time_s
                << ',' << inputs.size() << ',' << work->routes << ',' << work->hops
                << ',' << work->shared << ',' << (work->multiple ? "multiple" : work->shared ? "single" : "none")
                << ',' << int(work->upstream);
            if (row.proof) {
                const auto& proof = *row.proof;
                csv << ',' << proof.link << ',' << proof.latest_start_upper_s << ',' << proof.window_start_s
                    << ',' << proof.window_end_s << ',' << proof.demand_lower_s << ',' << proof.available_upper_s;
            } else csv << ",,,,,,";
            csv << '\n';
        }
        // 无效位置不在 SP 访问序列中。保留空 visit，不能把它们算作剪枝收益。
        for (hcds::ProcessorId p = 0; p < trials.size(); ++p) {
            if (trials[p]) continue;
            const bool memory = !c.ps.is_memory_feasible(p, node.memory_demand_mb);
            check(memory || !audit::inspect(c, inputs, p, full, prefix, nullptr), "missing feasible Full trial");
            start(p);
            csv << ',' << winner << ',' << (memory ? "memory" : "unreachable") << ",,,,,"
                << inputs.size() << ",,,,,,,,,,,\n";
        }
        prefix.commit(full, task);
    }
    check(prefix.transfer == full.reservations.size(), "invalid reservation commit order");
    check(csv.good(), "failed to write Step 8.2 audit");
}

}  // namespace step82
