#pragma once

#include "adaptive_gate.h"
#include "step84_audit.h"
#include "step85_design.h"

#include <set>

namespace step85 {

inline constexpr const char* position_header =
    "case,method,prefix,task,processor,visit,winner,incumbent_s,lower_s,eft_s,"
    "bin1,on1,hit1,bin2,on2,hit2,numeric";

namespace audit {
using namespace hcds;
using test::check;

inline auto visit_key(const ScreeningRecord& r) {
    return std::tie(r.task, r.processor, r.incumbent_s, r.lower_bound_s, r.checks);
}

inline auto gate_key(const ScreeningRecord& r) {
    return std::tie(r.bin1, r.on1, r.bin2, r.on2);
}

inline void same_action(const ScreeningRecord& actual, const ScreeningRecord& fixed) {
    auto proof = [](const CapacityProof& p) {
        return std::tie(p.link, p.latest_start_upper_s, p.window_start_s, p.window_end_s,
                        p.demand_lower_s, p.available_upper_s);
    };
    check(actual.action == fixed.action && actual.subwindow == fixed.subwindow &&
          bool(actual.proof) == bool(fixed.proof) &&
          (!fixed.proof || proof(*actual.proof) == proof(*fixed.proof)),
          "adaptive action or strict witness disagrees with fixed check");
}

// 不取调度器的预备路径、特征或工作区。从 Full 已提交的逐跳结束时刻重算历史占用。
inline void verify_features(const step45::Case& c, const TcaHeftResult& full, const ScreeningRecord& row,
                            const step82::audit::Inputs& edges, const step82::audit::Prefix& prefix,
                            bool pressure) {
    const auto target = c.ps.get_processor(row.processor).network_node_id;
    const double duration = c.ps.execution_time(c.dag.tasks().at(row.task), row.processor);
    detail::BoundedPosition pos{row.processor, duration};
    bool shared = false, busy = false;
    std::set<LinkId> seen;
    for (const auto& [source, bytes] : edges) {
        const auto from = full.plan.processor_for_task.at(source);
        if (from == row.processor || bytes == 0) continue;
        const auto route = c.net.find_route(c.ps.get_processor(from).network_node_id, target, bytes);
        check(bool(route), "no path for routed input");
        pos.inputs.push_back({*route, full.finish_times.at(source), bytes});
        if (route->links.empty()) continue;
        if (!seen.insert(route->links.back()).second) shared = true;
        for (auto id : route->links) {
            const auto& used = prefix.links.at(id).intervals();
            if (!used.empty() && used.rbegin()->second > full.finish_times.at(source)) busy = true;
        }
    }
    const auto count = pos.inputs.size();
    check(count > 0 && row.incumbent_s, "feature extraction before first optional stage");
    const double gap = *row.incumbent_s - row.lower_bound_s;
    const int size = count == 1 ? 0 : count == 2 ? 1 : count <= 4 ? 2 : 3;
    const int slack = gap == 0 ? 0 : gap <= duration ? 1 : gap <= 4 * duration ? 2 : 3;
    const int bin = size * 16 + busy * 8 + shared * 4 + slack;
    check(row.bin1 == bin && (row.bin2 == -1 || row.bin2 == bin), "feature differs from Full prefix");
    if (pressure) {
        // 在重建的前缀上重放压力规则。密度大于 1 只可启用检查，实际证据仍由 tight/fast 验算。
        const auto p = detail::pressure_curve(pos, *row.incumbent_s, c.net, prefix.slots[row.processor],
                                               prefix.links);
        check(row.on1 == p.envelope && (row.bin2 == -1 || row.on2 == p.shared), "wrong pressure gate");
    }
}

inline void verify_gate(Level level, int stage, bool reached, int bin, bool enabled, std::uint32_t& state) {
    if (!reached) {
        check(bin == -1 && !enabled, "decision at unreached stage");
        return;
    }
    check(bin >= 0 && bin < 64, "invalid adaptive bin");
    bool expected = false;
    switch (level) {
    case Level::Always: expected = true; break;
    case Level::Never: break;
    case Level::Reverse: expected = !detail::net_gain(stage, bin); break;
    case Level::Single:
    case Level::Multi:
    case Level::Shadow: expected = detail::net_gain(stage, bin); break;
    case Level::Predict: expected = detail::predicts(stage, bin); break;
    case Level::Pressure: return;  // 需用前缀日历，见 verify_features。
    case Level::Random:
        state ^= state << 13;
        state ^= state >> 17;
        state ^= state << 5;
        expected = (state & 1u) != 0;
        break;
    default: throw std::runtime_error("unknown adaptive policy");
    }
    check(expected == enabled, "wrong adaptive decision");
}

}  // namespace audit

// tight 与 fast 先通过 Step 8.4 的原轴核验和独立枚举，再充当同前缀下的机会标签。
// 即使某一位置未启用任何检查，也要核对其真实试排。审计输出只记录到达第一级的位置。
inline void audit_positions(std::ostream& csv, const step45::Case& c, const hcds::TcaHeftResult& full,
                            const hcds::SimulationResult& base,
                            const std::vector<hcds::SpTcaHeftResult>& reference,
                            const hcds::SimulationResult& sim, std::size_t m) {
    using namespace hcds;
    using test::check;
    check(m >= 7 && m < names.size() && reference.size() == names.size(), "bad adaptive method");
    const auto& current = reference[m];
    const auto& counts = current.counts;
    const auto level = levels[m];
    const bool shadow = level == Level::Shadow;
    check(!counts.by_pre && !counts.by_stop && !counts.by_slot && !counts.unsafe &&
          counts.evaluated == current.schedule.completed_trials, "bad adaptive trial counts");
    if (shadow) {
        // shadow 的筛选记录是假设判败，实际不舍弃任何候选，连下界排除也要试排。
        test::identical(full, base, current.schedule, sim);
        check(counts.feasible == test::trial_count(full) && counts.feasible == counts.evaluated &&
              !counts.by_lower_bound && !counts.by_capacity &&
              counts.zero_fallback == reference[8].counts.zero_fallback &&
              counts.numeric_fallback == reference[8].counts.numeric_fallback, "wrong shadow counts");
    } else {
        test::verify_pruning(full, base, current, sim);
    }
    check(current.audit.size() == counts.feasible && reference[5].audit.size() == counts.feasible &&
          reference[6].audit.size() == counts.feasible && (!shadow || reference[8].audit.size() == counts.feasible),
          "wrong adaptive audit size");

    csv << std::setprecision(std::numeric_limits<double>::max_digits10);
    std::vector<step82::audit::Inputs> incoming(c.dag.tasks().size());
    for (const auto& t : c.dag.tasks())
        for (const auto& e : c.dag.adjacency()[t.id]) incoming[e.to].emplace_back(t.id, e.data_size_bytes);
    step82::audit::Prefix prefix(c);
    std::uint32_t state = seed;
    std::size_t cursor = 0;
    for (std::size_t i = 0; i < full.scheduling_order.size(); ++i) {
        const auto task = full.scheduling_order[i];
        const auto& trials = full.trials.at(task);
        for (std::size_t j = 0; j < trials.size(); ++j, ++cursor) {
            const auto& row = current.audit.at(cursor);
            const auto& tight = reference[5].audit[cursor];
            const auto& fast = reference[6].audit[cursor];
            check(row.task == task && audit::visit_key(row) == audit::visit_key(tight) &&
                  audit::visit_key(row) == audit::visit_key(fast), "different visit, L or incumbent");
            if (shadow) {
                const auto& multi = reference[8].audit[cursor];
                check(audit::visit_key(row) == audit::visit_key(multi) &&
                      audit::gate_key(row) == audit::gate_key(multi), "shadow changed adaptive checks");
                audit::same_action(row, multi);
            }
            const bool reach1 = tight.checks == 2;
            const bool reach2 = level != Level::Single && row.on1 && tight.action == Screening::Evaluated;
            audit::verify_gate(level, 1, reach1, row.bin1, row.on1, state);
            audit::verify_gate(level, 2, reach2, row.bin2, row.on2, state);
            if (!reach1) {
                audit::same_action(row, tight);
                continue;
            }
            audit::verify_features(c, full, row, incoming[task], prefix, level == Level::Pressure);
            if (row.on1) {
                audit::same_action(row, row.on2 ? fast : tight);
            } else {
                check(row.action == Screening::Evaluated && !row.proof && !row.subwindow,
                      "skipped check cannot discard a trial");
            }
            const auto it = std::lower_bound(trials.begin(), trials.end(), row.processor,
                [](const auto& trial, ProcessorId p) { return trial.processor_id < p; });
            check(it != trials.end() && it->processor_id == row.processor && row.incumbent_s,
                  "missing Full trial or incumbent");
            csv << c.name << ',' << names[m] << ',' << i << ',' << task << ',' << row.processor << ','
                << j << ',' << full.plan.processor_for_task[task] << ',' << *row.incumbent_s << ','
                << row.lower_bound_s << ',' << it->finish_time_s << ',' << row.bin1 << ',' << int(row.on1)
                << ',' << int(tight.action == Screening::Capacity) << ',' << row.bin2 << ',' << int(row.on2)
                << ',' << int(fast.subwindow) << ',' << int(row.action == Screening::NumericFallback) << '\n';
        }
        prefix.commit(full, task);
    }
    check(cursor == counts.feasible && prefix.transfer == full.reservations.size() && csv.good(),
          "incomplete Step 8.5 audit");
}
}  // namespace step85
