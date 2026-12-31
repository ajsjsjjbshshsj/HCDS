#pragma once

#include "step82_audit.h"

namespace step84 {

inline constexpr const char* position_header =
    "case,method,prefix,task,processor,visit,winner,action,checks,incumbent_s,lower_s,eft_s,"
    "indegree,routes,hops,shared_links,deadlines,old_upstream,subwindow,proof_link,latest_start_s,"
    "window_start_s,window_end_s,demand_s,available_s,members";

namespace audit {
using namespace hcds;
using step82::audit::Inputs;
using step82::audit::Prefix;
using test::check;

struct Bound {
    double release, deadline, demand;
    std::size_t input, hop;
};
using Bounds = std::vector<Bound>;

// 从已排前驱重新寻路，逐条消息单独查旧日历。不得使用本候选其他消息的临时预约。
inline bool reconstruct(std::map<LinkId, Bounds>& links, const step45::Case& c, const Inputs& inputs,
                        const TcaHeftResult& full, const Prefix& prefix, const ScreeningRecord& row,
                        double deadline, bool propagate) {
    const double u = *row.incumbent_s;
    const auto gap = std::nextafter(u, test::inf) - u;
    const auto target = c.ps.get_processor(row.processor).network_node_id;
    std::size_t input = 0;
    for (const auto& [source, bytes] : inputs) {
        const auto from = full.plan.processor_for_task[source];
        if (from == row.processor || !bytes) continue;
        const auto route = c.net.find_route(c.ps.get_processor(from).network_node_id, target, bytes);
        check(route.has_value(), "missing candidate path");
        const auto& path = route->links;
        std::vector<double> ends(path.size());
        double end = deadline;
        for (std::size_t k = path.size(); k-- > 0;) {
            ends[k] = end;
            end = step82::audit::latest(end, c.net.get_link(path[k]).service_time_s(bytes));
        }
        // 最短路无重复链路。同一有向链路上的累加顺序由输入序号唯一确定。
        double release = full.finish_times.at(source);
        for (std::size_t k = 0; k < path.size(); ++k) {
            const auto id = path[k];
            const auto service = c.net.get_link(id).service_time_s(bytes);
            const auto demand = std::nextafter(service - gap, 0.0);
            if (release >= ends[k] || demand <= 0 ||
                (links[id].empty() && std::nextafter(demand, 0.0) == 0)) return false;
            links[id].push_back({release, ends[k], demand, input, k});
            if (k + 1 < path.size())
                release = propagate ? prefix.links[id].find_earliest(release, service).second
                                    : release + service;
        }
        ++input;
    }
    return true;
}

inline double demand_in(const Bounds& jobs, double a, double b, std::string* members = nullptr) {
    double demand = 0;
    for (const auto& j : jobs) {
        if (j.release < a || j.deadline > b) continue;
        demand = std::nextafter(demand + j.demand, 0.0);
        if (members) {
            if (!members->empty()) *members += '|';
            *members += std::to_string(j.input) + ":" + std::to_string(j.hop);
        }
    }
    return demand;
}

// 独立遍历所有端点。既不复用快速扫描器的树，也不从压缩的时轴减前缀。
inline bool overloaded(const Bounds& jobs, const IntervalCalendar& link) {
    for (const auto& left : jobs) {
        for (const auto& right : jobs) {
            const auto a = left.release, b = right.deadline;
            if (a < b && demand_in(jobs, a, b) > link.free_time_upper(a, b)) return true;
        }
    }
    return false;
}

inline std::string verify_window(const step45::Case& c, const Inputs& inputs, const TcaHeftResult& full,
                                 const Prefix& prefix, const ScreeningRecord& row, double duration,
                                 const std::string& method) {
    check(!row.subwindow || row.proof, "missing subwindow proof");
    if (row.checks != 2) {
        check(!row.proof, "window witness without a capacity check");
        if (row.checks == 1 && row.action != Screening::LowerBound) {
            const auto u = row.incumbent_s.value();
            const bool uncertain = row.lower_bound_s > u || !std::isfinite(std::nextafter(u, test::inf));
            check(row.action == (uncertain ? Screening::NumericFallback : Screening::Evaluated),
                  "invalid one-ulp fallback");
        }
        return {};
    }
    const bool propagate = method == "prop" || method == "propfast";
    const auto end = prefix.slots.at(row.processor).latest_start_upper(*row.incumbent_s, duration);
    std::map<LinkId, Bounds> links;
    if (!end || !reconstruct(links, c, inputs, full, prefix, row, *end, propagate)) {
        check(row.action == Screening::NumericFallback, "invalid hop must fall back");
        return {};
    }
    check(row.action == Screening::Evaluated || row.action == Screening::Capacity, "bad window action");
    const bool multi = method != "tight" && method != "prop";
    bool envelope = false, local = false;
    std::string members;
    for (const auto& [id, jobs] : links) {
        const auto& old = prefix.links.at(id);
        double left = test::inf, right = 0;
        bool common = true;
        for (const auto& j : jobs) {
            left = std::min(left, j.release);
            right = std::max(right, j.deadline);
            common = common && j.deadline == jobs.front().deadline;
        }
        if (demand_in(jobs, left, right) > old.free_time_upper(left, right)) envelope = true;
        const bool eligible = multi && jobs.size() >= 2 && (method != "suffix" || common);
        if (eligible && overloaded(jobs, old)) local = true;
        if (!row.proof || row.proof->link != id) continue;
        const auto& proof = *row.proof;
        const auto a = proof.window_start_s, b = proof.window_end_s;
        if (row.subwindow) {
            check(eligible && std::any_of(jobs.begin(), jobs.end(), [a](auto j) { return j.release == a; }) &&
                  std::any_of(jobs.begin(), jobs.end(), [b](auto j) { return j.deadline == b; }),
                  "not an admissible endpoint window");
        } else {
            check(a == left && b == right, "wrong link envelope");
        }
        check(a < b && proof.latest_start_upper_s == *end &&
              proof.demand_lower_s == demand_in(jobs, a, b, &members) &&
              proof.available_upper_s == old.free_time_upper(a, b) &&
              proof.demand_lower_s > proof.available_upper_s, "invalid original-axis witness");
    }
    check(bool(row.proof) == !members.empty(), "absent link or empty witness");
    check(envelope == (row.proof && !row.subwindow), "incorrect envelope decision");
    // 预算版允许漏报。其余版本在其适用的链路上应覆盖所有整跳包含窗。
    if (method != "limited") check(bool(row.proof) == (envelope || local), "missed overload");
    return members;
}
}  // namespace audit

inline void audit_positions(std::ostream& csv, const step45::Case& c, const hcds::TcaHeftResult& full,
                            const hcds::SimulationResult& base, const hcds::SpTcaHeftResult& audited,
                            const hcds::SimulationResult& sim, const std::string& method) {
    using namespace hcds;
    using test::check;
    check(method == "tight" || method == "suffix" || method == "limited" || method == "fast" ||
          method == "prop" || method == "propfast", "unknown Step 8.4 method");
    test::verify_pruning(full, base, audited, sim);
    check(!audited.counts.by_pre && !audited.counts.by_stop && !audited.counts.unsafe &&
          !audited.counts.by_slot && audited.schedule.completed_trials == audited.counts.evaluated,
          "unexpected screening stage or complete trial count");
    std::vector<audit::Inputs> incoming(c.dag.tasks().size());
    for (const auto& t : c.dag.tasks())
        for (const auto& e : c.dag.adjacency()[t.id]) incoming[e.to].emplace_back(t.id, e.data_size_bytes);

    csv << std::setprecision(std::numeric_limits<double>::max_digits10);
    audit::Prefix prefix(c);
    std::size_t cursor = 0;
    for (std::size_t i = 0; i < full.scheduling_order.size(); ++i) {
        const auto task = full.scheduling_order[i];
        const auto& node = c.dag.tasks()[task];
        const auto& inputs = incoming[task];
        const auto winner = full.plan.processor_for_task[task];
        std::vector<const ProcessorTrial*> all(c.ps.size(), nullptr);
        const ProcessorTrial* best = nullptr;
        for (const auto& trial : full.trials[task]) {
            const auto p = trial.processor_id;
            check(!all.at(p) && c.ps.is_memory_feasible(p, node.memory_demand_mb), "invalid Full trial");
            all[p] = &trial;
            if (!best || std::tie(trial.finish_time_s, p) < std::tie(best->finish_time_s, best->processor_id))
                best = &trial;
        }
        check(best && test::trial_key(*best) == std::tie(winner, full.data_ready_times[task],
              full.start_times[task], full.finish_times[task]), "wrong winner or committed computation");
        auto start = [&](ProcessorId p) {
            csv << c.name << ',' << method << ',' << i << ',' << task << ',' << p << ',';
        };
        for (std::size_t j = 0; j < full.trials[task].size(); ++j) {
            const auto& row = audited.audit.at(cursor++);
            const auto p = row.processor;
            const auto work = step82::audit::inspect(c, inputs, p, full, prefix, nullptr);
            check(work.has_value(), "unreachable Full trial");
            const auto duration = c.ps.execution_time(node, p);
            // 与 capacity 共用实际访问顺序、L 及进入容量级的条件，截止和证据另行审计。
            auto basic = row;
            basic.proof.reset();
            step82::audit::verify_checks(basic, *work, duration, prefix, "capacity");
            const auto members = audit::verify_window(c, inputs, full, prefix, row, duration, method);
            start(p);
            csv << j << ',' << winner << ',' << step82::audit::action_name(row.action) << ','
                << std::string("LC", row.checks) << ',';
            if (row.incumbent_s) csv << *row.incumbent_s;
            csv << ',' << row.lower_bound_s << ',' << all.at(p)->finish_time_s
                << ',' << inputs.size() << ',' << work->routes << ',' << work->hops
                << ',' << work->shared << ',' << (work->multiple ? "multiple" : work->shared ? "single" : "none")
                << ',' << int(work->upstream) << ',' << int(row.subwindow);
            if (row.proof) {
                const auto& proof = *row.proof;
                csv << ',' << proof.link << ',' << proof.latest_start_upper_s << ',' << proof.window_start_s
                    << ',' << proof.window_end_s << ',' << proof.demand_lower_s << ',' << proof.available_upper_s
                    << ',' << members;
            } else csv << ",,,,,,,";
            csv << '\n';
        }
        for (ProcessorId p = 0; p < all.size(); ++p) {
            if (all[p]) continue;
            const bool memory = !c.ps.is_memory_feasible(p, node.memory_demand_mb);
            check(memory || !step82::audit::inspect(c, inputs, p, full, prefix, nullptr), "missing feasible trial");
            start(p);
            csv << ',' << winner << ',' << (memory ? "memory" : "unreachable") << ",,,,,"
                << inputs.size() << ",,,,,,,,,,,,,\n";
        }
        prefix.commit(full, task);
    }
    check(prefix.transfer == full.reservations.size() && csv.good(), "incomplete Step 8.4 audit");
}

}  // namespace step84
