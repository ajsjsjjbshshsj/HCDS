#include "record_csv.h"
#include "step51_cases.h"

#include "hcds/heft_scheduler.h"
#include "hcds/joint_placement.h"
#include "hcds/schedule_diagnostics.h"
#include "hcds/simulator.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <iostream>
#include <sstream>
#include <stdexcept>

namespace {
using namespace hcds;
using step45::Case;
using records::Csv;
using Rule = PlacementRule;
using Reason = PlacementReason;

struct Strategy {
    const char* name;
    Rule rule;
};

constexpr Strategy strategies[] = {
    {"full", Rule::Disabled}, {"x_only", Rule::XOnly}, {"j_only", Rule::JoinOnly},
    {"planned", Rule::PlannedOrder}, {"no_slots", Rule::IgnoreSlots}, {"joint", Rule::Joint}
};

const char* label(Reason reason) {
    switch (reason) {
        case Reason::NotSingleInputExit: return "not_single_input_exit";
        case Reason::NotOneHop: return "not_one_hop";
        case Reason::NoContention: return "uncontended";
        case Reason::MultipleCompetitors: return "third_request";
        case Reason::NotExitJoin: return "not_exit_join";
        case Reason::EqualRequest: return "equal_time";
        case Reason::NoReversal: return "no_flip";
        case Reason::LocalInfeasible: return "infeasible";
        case Reason::SlotConflict: return "slot_conflict";
        case Reason::TimeOverflow: return "overflow";
        case Reason::Tie: return "tie";
        case Reason::NoGain: return "no_gain";
        case Reason::Moved: return "moved";
    }
    throw std::logic_error("unknown placement reason");
}

std::string slots(const TcaHeftResult& s, std::size_t count) {
    std::vector<bool> placed(s.scheduling_order.size());
    for (std::size_t k = 0; k < count; ++k) placed[s.scheduling_order[k]] = true;
    std::ostringstream out;
    for (const auto& slot : s.plan.execution_order) {
        out << '[';
        bool first = true;
        for (const auto id : slot) {
            if (!placed[id]) continue;
            if (!first) out << ' ';
            out << id;
            first = false;
        }
        out << ']';
    }
    return out.str();
}

struct Report {
    Csv runs, steps, pairs, timings;
    explicit Report(const std::filesystem::path& dir)
        : runs(dir / "runs.csv",
               "case_id,strategy,tasks,feasible_trials,projections,compared,moved,first_diff_task,"
               "slots,plan_s,replay_s,full_s,heft_s,compute_s,service_s,wait_s,links"),
          steps(dir / "steps.csv",
                "case_id,strategy,step,task,reason,trial_count,projections,default_p,local_p,"
                "keep_score,local_score,selected_p"),
          pairs(dir / "pairs.csv",
                "case_id,step,choice,prefix,slots,x,a,j,b,link,request_x,request_j,plan_f_start,"
                "plan_f_end,plan_e_start,plan_e_end,f_start,f_end,e_start,e_end,plan_x,plan_j,"
                "corrected_x,corrected_j,free_x,free_j,other,q,replay_x,replay_j,replay_s"),
          timings(dir / "timings.csv", "case_id,strategy,ns1,ns2,ns3,ns4,ns5,median_ns") {}

    void close() {
        for (auto* csv : {&runs, &steps, &pairs, &timings}) csv->file.close();
    }
};

JointPlacementResult schedule(const Case& c, const StaticCommunicationCosts& costs, Rule rule) {
    if (rule == Rule::Disabled) {
        return {FullTcaHeftScheduler{}.schedule(c.dag, c.ps, c.net, costs), {}};
    }
    return JointPlacementScheduler{}.schedule(c.dag, c.ps, c.net, costs, rule);
}

SimulationResult replay(const Case& c, const TcaHeftResult& plan) {
    auto result = Simulator{}.run(c.dag, c.ps, c.net, plan.plan);
    diagnose_full(c.dag, c.ps, c.net, plan, result);
    return result;
}

void record_pair(Report& report, const Case& c, const StaticCommunicationCosts& costs,
                 const TcaHeftResult& full, const SimulationResult& base,
                 const PlacementDecision& d, std::size_t step) {
    // 在原 Full 前缀只改这一步，两案的后续都走常规 Full。绝不将模拟值送回调度器。
    const auto local = local_placement_control(c.dag, c.ps, c.net, costs, d.task);
    const auto after = replay(c, local);
    const auto& p = *d.comparison;
    const auto prefix = slots(full, step);
    if (prefix != slots(local, step)) throw std::logic_error("control changed prefix");
    auto row = [&](bool move, const TcaHeftResult& plan, const SimulationResult& sim) {
        const auto& e = move ? p.planned_join : p.corrected_join;
        const auto& option = move ? p.local : p.keep;
        const auto& f = p.corrected_x;
        using Time = std::optional<double>;
        report.pairs.row(c.name, step, move ? "local" : "keep", prefix, slots(plan, step + 1),
                         d.task, p.producer_x, p.join, p.producer_join, e.link_id, p.request_x_s,
                         p.request_join_s, move ? Time{} : Time{p.planned_x.start_time_s},
                         move ? Time{} : Time{p.planned_x.finish_time_s}, p.planned_join.start_time_s,
                         p.planned_join.finish_time_s, move ? Time{} : Time{f.start_time_s},
                         move ? Time{} : Time{f.finish_time_s}, e.start_time_s, e.finish_time_s,
                         option.planned.x_s, option.planned.join_s, option.corrected.x_s,
                         option.corrected.join_s, option.without_slots.x_s, option.without_slots.join_s,
                         p.other_finish_s, option.score, sim.tasks[d.task].finish_time_s,
                         sim.tasks[p.join].finish_time_s, sim.makespan_s);
    };
    row(false, full, base);
    row(true, local, after);
}

void experiment(Report& report, const Case& c) {
    const auto costs = c.costs();
    const auto heft = HeftScheduler{}.schedule(c.dag, c.ps, costs);
    const double heft_s = Simulator{}.run(c.dag, c.ps, c.net, heft.plan).makespan_s;
    const auto full = FullTcaHeftScheduler{}.schedule(c.dag, c.ps, c.net, costs);
    const auto base = replay(c, full);
    const auto n = c.dag.tasks().size();
    for (const auto& strategy : strategies) {
        JointPlacementResult run;
        if (strategy.rule != Rule::Disabled) run = schedule(c, costs, strategy.rule);
        const auto& s = strategy.rule == Rule::Disabled ? full : run.schedule;
        const auto& sim = strategy.rule == Rule::Disabled ? base : replay(c, s);
        std::optional<TaskId> diff;
        std::size_t trials = 0, compared = 0, moved = 0, projections = 0;
        for (std::size_t k = 0; k < n; ++k) {
            const auto id = s.scheduling_order[k];
            const auto chosen = s.plan.processor_for_task[id];
            trials += s.trials[id].size();
            if (!diff && chosen != full.plan.processor_for_task[id]) diff = id;
            if (strategy.rule == Rule::Disabled) continue;
            const auto& d = run.decisions.at(k);
            projections += d.projections;
            if (d.reason == Reason::NotSingleInputExit) continue;
            std::optional<ProcessorId> local;
            std::optional<double> keep_score, local_score;
            if (d.comparison) {
                ++compared;
                if (d.reason == Reason::Moved) ++moved;
                local = d.comparison->local.trial.processor_id;
                keep_score = d.comparison->keep.score;
                local_score = d.comparison->local.score;
                // 本开发集每张图最多有一个可比较步骤，不把不同前缀混入此表。
                if (compared > 1 || slots(full, k) != slots(s, k)) {
                    throw std::logic_error("not a common Full prefix");
                }
                if (strategy.rule == Rule::Joint) record_pair(report, c, costs, full, base, d, k);
            }
            report.steps.row(c.name, strategy.name, k, id, label(d.reason), s.trials[id].size(),
                             d.projections, d.default_processor, local, keep_score, local_score, chosen);
        }
        report.runs.row(c.name, strategy.name, n, trials, projections, compared, moved, diff,
                        slots(s, n), s.predicted_makespan, sim.makespan_s, base.makespan_s, heft_s,
                        sim.total_computation_time_s, sim.total_communication_service_time_s,
                        sim.total_link_wait_time_s, c.net.link_count());

        std::array<long long, 5> ns{};
        for (auto& elapsed : ns) {
            const auto start = std::chrono::steady_clock::now();
            const auto repeat = schedule(c, costs, strategy.rule);
            const auto end = std::chrono::steady_clock::now();
            elapsed = std::chrono::duration_cast<std::chrono::nanoseconds>(end - start).count();
            if (repeat.schedule.plan.execution_order != s.plan.execution_order) {
                throw std::logic_error("timed run changed placement");
            }
        }
        auto sorted = ns;
        std::sort(sorted.begin(), sorted.end());
        report.timings.row(c.name, strategy.name, ns[0], ns[1], ns[2], ns[3], ns[4], sorted[2]);
    }
}
}  // namespace

int main(int argc, char** argv) try {
    if (argc != 2) throw std::invalid_argument("usage: step51_ablation OUTPUT_DIR");
    std::filesystem::create_directories(argv[1]);
    Report report(argv[1]);
    step51::for_each_case([&](const Case& c) { experiment(report, c); });
    report.close();
    return 0;
} catch (const std::exception& e) {
    std::cerr << e.what() << '\n';
    return 1;
}
