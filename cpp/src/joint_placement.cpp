#include "placement_trial.h"
#include "simulation_time.h"

#include <algorithm>
#include <stdexcept>
#include <tuple>
#include <utility>

namespace hcds::detail {
namespace {

double score(PlacementRule rule, const PlacementOption& option, double other) {
    const auto& corrected = option.corrected;
    if (rule == PlacementRule::XOnly) return corrected.x_s;
    if (rule == PlacementRule::JoinOnly) return corrected.join_s;
    const auto& times = rule == PlacementRule::PlannedOrder ? option.planned
                      : rule == PlacementRule::IgnoreSlots ? option.without_slots : corrected;
    return std::max({times.join_s, times.x_s, other});
}

struct Projection {
    const TcaHeftResult& prefix;
    const ProcessorSet& ps;
    const Dag& dag;
    TaskId j, x;
    double other;
    PlacementRule rule;

    // 两项都是出口。只要其他槽区间保持原位，就不会改变任何已排生产者或其他输入。
    std::optional<PlacementOption> evaluate(const ProcessorTrial& trial, double ready_j,
                                            double ready_x) const {
        const auto pj = prefix.plan.processor_for_task[j], px = trial.processor_id;
        const double dj = ps.execution_time(dag.tasks()[j], pj);
        const double dx = ps.execution_time(dag.tasks()[x], px);
        const CompletionEstimate no_slots{finish_time(ready_j, dj), finish_time(ready_x, dx)};
        auto corrected = no_slots;
        auto timing = [&](TaskId id) {
            if (id == x) return std::make_pair(trial.start_time_s, trial.finish_time_s);
            return std::make_pair(prefix.start_times[id], prefix.finish_times[id]);
        };
        // 前缀按提交顺序保存。用与 Full 导出计划完全相同的稳定插空次序。
        auto check_slot = [&](ProcessorId p) {
            auto order = prefix.plan.execution_order[p];
            if (p == px) order.push_back(x);
            std::stable_sort(order.begin(), order.end(),
                             [&](TaskId a, TaskId b) { return timing(a) < timing(b); });
            double release = 0;
            bool seen_join = false;
            for (const auto id : order) {
                if (id == j) {
                    seen_join = true;
                    corrected.join_s = finish_time(std::max(ready_j, release), dj);
                    release = corrected.join_s;
                } else if (id == x) {
                    if (pj == px && !seen_join) return false;
                    corrected.x_s = finish_time(std::max(ready_x, release), dx);
                    release = corrected.x_s;
                } else {
                    if (release > prefix.start_times[id]) return false;
                    release = prefix.finish_times[id];
                }
            }
            return true;
        };
        if (!check_slot(pj) || (px != pj && !check_slot(px))) return std::nullopt;
        PlacementOption option{trial, {prefix.finish_times[j], trial.finish_time_s},
                               corrected, no_slots, 0};
        option.score = score(rule, option, other);
        return option;
    }
};

}  // namespace

PlacementDecision assess_placement(
    const Dag& dag, const ProcessorSet& ps, const NetworkTopology& net,
    const std::vector<std::vector<Input>>& inputs, const TcaHeftResult& prefix,
    TaskId x, const ProcessorTrial& winner, const std::vector<TransferRecord>& transfers,
    PlacementRule rule) {
    using Reason = PlacementReason;
    auto skip = [&](Reason reason, std::size_t count = 0) {
        return PlacementDecision{x, winner.processor_id, reason, count};
    };
    if (!dag.adjacency()[x].empty() || inputs[x].size() != 1) {
        return skip(Reason::NotSingleInputExit);
    }
    if (transfers.size() != 1 || transfers[0].hops.size() != 1) return skip(Reason::NotOneHop);
    const auto& f = transfers[0].hops[0];
    if (f.start_time_s == f.finish_time_s) return skip(Reason::NotOneHop);

    // 只允许已提交日历中该有向链路恰有一个占用者。平行链路按 ID 区分。
    const TransferRecord* competing = nullptr;
    for (const auto& t : prefix.reservations) {
        for (const auto& h : t.hops) {
            if (h.link_id != f.link_id || h.start_time_s == h.finish_time_s) continue;
            if (competing) return skip(Reason::MultipleCompetitors);
            competing = &t;
        }
    }
    if (!competing) return skip(Reason::NoContention);
    if (competing->hops.size() != 1) return skip(Reason::NotOneHop);
    const auto& e = competing->hops[0];
    const auto j = competing->destination_task_id;
    if (inputs[j].size() < 2 || !dag.adjacency()[j].empty()) return skip(Reason::NotExitJoin);

    const auto a = transfers[0].source_task_id, b = competing->source_task_id;
    const double rf = prefix.finish_times[a], re = prefix.finish_times[b];
    const bool shared_only = rule == PlacementRule::SharedOnly;
    if (!shared_only && rf == re) return skip(Reason::EqualRequest);
    if (!shared_only && (rf > re || e.start_time_s != re || e.finish_time_s > f.start_time_s)) {
        return skip(Reason::NoReversal);
    }
    const auto& link = net.get_link(f.link_id);
    const auto local_id = prefix.plan.processor_for_task[a];
    // 同一步的 Full 已经试过所有内存可行的位置。选本地时唯一输入无需路由。
    const auto& trials = prefix.trials[x];
    const auto local = std::find_if(trials.begin(), trials.end(), [&](const ProcessorTrial& t) {
        return t.processor_id == local_id;
    });
    if (local == trials.end()) return skip(Reason::LocalInfeasible);

    std::size_t count = 0;
    try {
        // 原触发只可能让 f 在先。仅共享对照还允许 e 在先或两段不重叠。
        // 同刻只按静态 ID 预计次序，不能读重放中的申请轮次。
        const bool f_first = !shared_only || std::tie(rf, a, x) < std::tie(re, b, j);
        const double start_f = f_first ? rf : std::max(rf, e.finish_time_s);
        const double end_f = finish_time(start_f, link.service_time_s(transfers[0].data_size_bytes));
        if (!shared_only && re >= end_f) return skip(Reason::NoReversal);
        const double start_e = f_first ? std::max(re, end_f) : re;
        const double end_e = finish_time(start_e, link.service_time_s(competing->data_size_bytes));
        double other = 0;
        for (const auto& slot : prefix.plan.execution_order) {
            for (const auto id : slot) {
                if (id != j) other = std::max(other, prefix.finish_times[id]);
            }
        }
        const Projection projection{prefix, ps, dag, j, x, other, rule};
        // e 只会延后，原输入最大值与新 e 到达时间取最大值即覆盖 J 的所有输入。
        const auto ready = prefix.data_ready_times[j];
        ++count;
        const auto keep = projection.evaluate(winner, std::max(ready, end_e), end_f);
        ++count;
        const auto move = projection.evaluate(*local, ready, rf);
        if (!keep || !move) return skip(Reason::SlotConflict, count);
        const auto reason = move->score < keep->score ? Reason::Moved
                          : move->score == keep->score ? Reason::Tie : Reason::NoGain;
        return {x, winner.processor_id, reason, count,
                PlacementComparison{a, b, j, rf, re, other, f, e,
                                    {f.link_id, start_f, end_f, start_f - rf},
                                    {e.link_id, start_e, end_e, start_e - re},
                                    *keep, *move}};
    } catch (const std::overflow_error&) {
        // 仅评分副本的时间不可表示。常规 Full 的校验异常仍由调用者处理。
        return skip(Reason::TimeOverflow, count);
    }
}

}  // namespace hcds::detail
