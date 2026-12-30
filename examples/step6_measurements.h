#pragma once

#include "hcds/placement_controls.h"
#include "hcds/schedule_diagnostics.h"
#include "hcds/simulator.h"
#include "record_csv.h"
#include "step6_cases.h"
#include "verify_pruning.h"

#include <array>
#include <map>
#include <string>
#include <utility>

namespace step6 {
using namespace hcds;
using test::check;
using records::Csv;
using Rule = PlacementRule;
using Reason = PlacementReason;

struct Output {
    Csv runs, controls, pruning, pairs, online, links, traces, diagnostic;
    explicit Output(const std::filesystem::path& dir)
        : runs(dir / "runs.csv", "case,mode,planned_s,makespan_s,compute_s,service_s,wait_s,utilization,peak,trials,first_diff"),
          controls(dir / "controls.csv", "case,mode,projections,triggered,compared,moved,eligibility,hops,idle,multiple,join,equal_request,no_flip,infeasible,conflict,overflow,tie,no_gain,accepted"),
          pruning(dir / "pruning.csv", "case,mode,feasible,trials,lower,capacity,slot,zero,numeric,min_loss_s"),
          pairs(dir / "pairs.csv", "case,step,x,j,a,b,link,default_p,local_p,prefix,keep_slots,local_slots,rf,re,plan_f,plan_e,corrected_f,corrected_e,planned_x,planned_j,keep_x,keep_j,local_x,local_j,free_x,free_j,free_local_x,free_local_j,other,keep_q,local_q,x_only,j_only,planned,no_slots,joint,keep_end_x,keep_end_j,local_end_x,local_end_j,keep_s,local_s"),
          online(dir / "strict.csv", "case,processor_start_by_task"),
          links(dir / "links.csv", "case,mode,busy_seconds"),
          traces(dir / "events.csv", "case,mode,type,task,source,resource,hop,planned_start,planned_end,ready,start,end"),
          diagnostic(dir / "diagnostics.csv", "case,reversed_links,exposed_join_inputs,finish_chain_inputs,first_joint_vs_x") {}

    void close() {
        for (auto* csv : {&runs, &controls, &pruning, &pairs, &online, &links, &traces, &diagnostic}) {
            csv->file.close();
        }
    }
};

inline SimulationResult replay(const Case& c, const SimulationPlan& plan) {
    return Simulator{}.run(c.dag, c.ps, c.net, plan);
}

inline void decisions(Output& out, const Case& c, const char* mode, const JointPlacementResult& run) {
    std::array<std::size_t, static_cast<std::size_t>(Reason::Moved) + 1> reasons{};
    std::size_t attempts = 0, triggered = 0, compared = 0;
    check(run.decisions.size() == c.dag.tasks().size(), "missing decisions");
    for (const auto& d : run.decisions) {
        ++reasons.at(static_cast<std::size_t>(d.reason));
        attempts += d.projections;
        triggered += d.projections != 0;
        compared += d.comparison.has_value();
        check(d.projections <= 2 && (!d.comparison || d.projections == 2), "budget");
    }
    out.controls.file << c.name << ',' << mode << ',' << attempts << ',' << triggered << ','
                      << compared << ',' << reasons.back();
    for (auto count : reasons) out.controls.field(count);
    out.controls.file << '\n';
}

// Check every modeled dependency, including broadcast and reduction edges in every round.
inline std::vector<double> validate_run(const Case& c, const SimulationResult& sim) {
    check(sim.tasks.size() == c.dag.tasks().size() && sim.makespan_s > 0, "incomplete simulation");
    std::map<std::pair<TaskId, TaskId>, double> remote;
    std::vector<double> busy(c.net.link_count());
    for (const auto& tx : sim.transfers) {
        auto ready = sim.tasks.at(tx.source_task_id).finish_time_s;
        for (const auto& h : tx.hops) {
            check(h.start_time_s >= ready && h.finish_time_s >= h.start_time_s, "premature service");
            ready = h.finish_time_s;
            busy.at(h.link_id) += h.finish_time_s - h.start_time_s;
        }
        check(remote.emplace(std::make_pair(tx.source_task_id, tx.destination_task_id), ready).second,
              "duplicate transfer");
    }
    for (const auto& t : sim.tasks) {
        check(t.state == TaskState::Completed && t.start_time_s >= t.ready_time_s &&
              c.ps.is_memory_feasible(t.processor_id, c.dag.tasks().at(t.task_id).memory_demand_mb),
              "invalid task");
        for (const auto& edge : c.dag.adjacency().at(t.task_id)) {
            const auto& dest = sim.tasks.at(edge.to);
            double ready = t.finish_time_s;
            if (edge.data_size_bytes > 0 && t.processor_id != dest.processor_id) {
                const auto key = std::make_pair(t.task_id, edge.to);
                ready = remote.at(key);
                remote.erase(key);
            }
            check(ready <= dest.start_time_s, "dependency violated");
        }
    }
    check(remote.empty(), "extraneous transfer");
    for (double t : busy) check(t <= sim.makespan_s, "link exceeds capacity");
    return busy;
}

inline void write_result(Output& out, const Case& c, const char* mode, const SimulationResult& sim,
                         const TcaHeftResult& full, std::optional<double> estimate = {},
                         std::optional<std::size_t> trials = {}) {
    const auto busy = validate_run(c, sim);
    std::optional<TaskId> diff;
    for (const auto id : full.scheduling_order) {
        if (sim.tasks[id].processor_id != full.plan.processor_for_task[id]) {
            diff = id;
            break;
        }
    }
    const auto m = sim.makespan_s;
    out.runs.row(c.name, mode, estimate, m, sim.total_computation_time_s,
                 sim.total_communication_service_time_s, sim.total_link_wait_time_s,
                 sim.total_communication_service_time_s / (busy.size() * m),
                 *std::max_element(busy.begin(), busy.end()) / m, trials, diff);
    auto& log = out.links.file;
    log << c.name << ',' << mode << ',';
    for (std::size_t id = 0; id < busy.size(); ++id) {
        if (busy[id] > 0) log << id << '=' << busy[id] << '|';
    }
    log << '\n';
}

inline std::string order(const TcaHeftResult& plan, std::size_t n) {
    std::vector<bool> taken(plan.scheduling_order.size());
    for (std::size_t i = 0; i < n; ++i) taken[plan.scheduling_order[i]] = true;
    std::ostringstream s;
    for (const auto& slot : plan.plan.execution_order) {
        s << '[';
        for (auto id : slot) if (taken[id]) s << id << ' ';
        s << ']';
    }
    return s.str();
}

inline void trace(Output& out, const Case& c, const char* mode,
                  const TcaHeftResult& s, const SimulationResult& sim) {
    for (const auto& t : sim.tasks) {
        const auto i = t.task_id;
        out.traces.row(c.name, mode, "task", i, "", t.processor_id, "", s.start_times[i],
                       s.finish_times[i], t.ready_time_s, t.start_time_s, t.finish_time_s);
    }
    for (const auto& h : diagnose_full(c.dag, c.ps, c.net, s, sim).hops) {
        const auto& p = h.planned.value();
        out.traces.row(c.name, mode, "hop", h.destination, h.source, h.link, h.hop_index,
                       p.start_s, p.finish_s, h.replay.request_s, h.replay.start_s, h.replay.finish_s);
    }
}

inline auto hop_key(const HopRecord& h) {
    return std::tie(h.link_id, h.start_time_s, h.finish_time_s, h.waiting_time_s);
}

inline auto estimate_key(const PlacementOption& p) {
    return std::make_tuple(test::trial_key(p.trial), p.planned.x_s, p.planned.join_s,
                           p.corrected.x_s, p.corrected.join_s, p.without_slots.x_s, p.without_slots.join_s);
}

inline auto comparison_key(const PlacementComparison& p) {
    return std::make_tuple(p.producer_x, p.producer_join, p.join, p.request_x_s, p.request_join_s,
        p.other_finish_s, hop_key(p.planned_x), hop_key(p.planned_join), hop_key(p.corrected_x),
        hop_key(p.corrected_join), estimate_key(p.keep), estimate_key(p.local));
}

// All five rules inspect exactly the prefixes of the independent Full run.
// No branch is allowed to change the prefix used for the next comparison.
inline void paired_prefixes(Output& out, const Case& c, const StaticCommunicationCosts& costs,
                            const TcaHeftResult& full, const SimulationResult& base) {
    std::vector<std::vector<PlacementDecision>> records;
    for (const auto rule : {Rule::Joint, Rule::XOnly, Rule::JoinOnly, Rule::PlannedOrder, Rule::IgnoreSlots}) {
        auto obs = inspect_full_prefixes(c.dag, c.ps, c.net, costs, rule);
        test::identical(full, base, obs.schedule, base);
        if (rule == Rule::Joint) decisions(out, c, "fixed", obs);
        records.push_back(std::move(obs.decisions));
    }
    for (std::size_t k = 0; k < full.scheduling_order.size(); ++k) {
        const auto& d = records[0].at(k);
        for (const auto& group : records) {
            const auto& alt = group.at(k);
            check(alt.task == d.task && alt.default_processor == d.default_processor &&
                  alt.projections == d.projections && alt.comparison.has_value() == d.comparison.has_value(),
                  "different fixed-prefix eligibility");
            if (d.comparison) {
                check(comparison_key(*d.comparison) == comparison_key(*alt.comparison), "different projections");
            } else {
                check(d.reason == alt.reason, "different fallback");
            }
        }
        if (!d.comparison) continue;
        const auto& p = *d.comparison;
        const auto local = local_placement_control(c.dag, c.ps, c.net, costs, d.task);
        check(order(full, k) == order(local, k) &&
              local.plan.processor_for_task[d.task] == p.local.trial.processor_id, "wrong intervention");
        const auto changed = replay(c, local.plan);
        validate_run(c, changed);
        auto moved = [&](int i) { return int(records[i][k].reason == Reason::Moved); };
        auto span = [](const HopRecord& hop) {
            std::ostringstream s;
            s << std::setprecision(17) << hop.start_time_s << '|' << hop.finish_time_s;
            return s.str();
        };
        out.pairs.row(c.name, k, d.task, p.join, p.producer_x, p.producer_join, p.planned_x.link_id,
            d.default_processor, p.local.trial.processor_id, order(full, k), order(full, k+1), order(local, k+1),
            p.request_x_s, p.request_join_s, span(p.planned_x), span(p.planned_join),
            span(p.corrected_x), span(p.corrected_join), p.keep.planned.x_s, p.keep.planned.join_s,
            p.keep.corrected.x_s, p.keep.corrected.join_s, p.local.corrected.x_s, p.local.corrected.join_s,
            p.keep.without_slots.x_s, p.keep.without_slots.join_s, p.local.without_slots.x_s,
            p.local.without_slots.join_s,
            p.other_finish_s, p.keep.score, p.local.score, moved(1), moved(2), moved(3), moved(4), moved(0),
            base.tasks[d.task].finish_time_s, base.tasks[p.join].finish_time_s,
            changed.tasks[d.task].finish_time_s, changed.tasks[p.join].finish_time_s,
            base.makespan_s, changed.makespan_s);
    }
}

}  // namespace step6
