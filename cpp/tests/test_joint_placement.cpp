#include "compare_schedules.h"
#include "step51_cases.h"
#include "test_support.h"

#include "hcds/simulator.h"
#include "hcds/joint_placement.h"

#include <algorithm>

namespace {
using namespace hcds;
using namespace test;

void six_pairs() {
    for (int t = 4; t <= 9; ++t) {
        const auto c = step45::competition(true, 3, 3 * t);
        const auto full = FullTcaHeftScheduler{}.schedule(c.dag, c.ps, c.net, c.costs());
        const auto result = JointPlacementScheduler{}.schedule(c.dag, c.ps, c.net, c.costs());
        const auto& selected = result.schedule;
        const auto r = Simulator{}.run(c.dag, c.ps, c.net, selected.plan);
        check(full.plan.processor_for_task[4] == 2, "Full control");
        check(selected.plan.processor_for_task[4] == (t > 6 ? 0u : 2u),
              "joint comparison must move only the final three X placements");
        check(r.makespan_s == std::min(5 + t, std::max(11, 3 + t)), "joint makespan");
    }
}

using Rule = PlacementRule;
using Reason = PlacementReason;
using step45::Case;

JointPlacementResult plan(const Case& c, Rule rule) {
    return JointPlacementScheduler{}.schedule(c.dag, c.ps, c.net, c.costs(), rule);
}

SimulationResult replay(const Case& c, const TcaHeftResult& s) {
    return Simulator{}.run(c.dag, c.ps, c.net, s.plan);
}

const PlacementDecision& decision(const JointPlacementResult& run, TaskId id) {
    for (const auto& d : run.decisions) {
        if (d.task == id) return d;
    }
    throw std::runtime_error("missing decision");
}

void compare_scores() {
    for (int t = 4; t <= 9; ++t) {
        const auto c = step45::competition(true, 3, 3 * t);
        for (auto rule : {Rule::Joint, Rule::XOnly, Rule::JoinOnly, Rule::PlannedOrder,
                          Rule::IgnoreSlots}) {
            const auto run = plan(c, rule);
            const auto& d = decision(run, 4);
            check(d.comparison && d.projections == 2 && d.default_processor == 2, "two projections");
            const auto& pair = *d.comparison;
            const auto& a = pair.keep;
            const auto& b = pair.local;
            check(pair.join == 3 && pair.other_finish_s == 2 && pair.request_x_s == 1 &&
                  pair.request_join_s == 2 && pair.planned_x.start_time_s == 3 &&
                  pair.planned_join.start_time_s == 2 && pair.corrected_x.start_time_s == 1 &&
                  pair.corrected_join.start_time_s == 4, "same prefix and link order");
            check(a.planned.x_s == 9 && a.planned.join_s == 3 + t && a.corrected.x_s == 7 &&
                  a.corrected.join_s == 5 + t && b.corrected.x_s == 11 &&
                  b.corrected.join_s == 3 + t && b.without_slots.x_s == 10, "estimate components");
            const double keep = rule == Rule::XOnly ? 7 : rule == Rule::PlannedOrder
                              ? std::max(9, 3 + t) : 5 + t;
            const double move = rule == Rule::XOnly ? 11 : rule == Rule::JoinOnly ? 3 + t
                              : std::max(rule == Rule::IgnoreSlots ? 10 : 11, 3 + t);
            check(a.score == keep && b.score == move && (d.reason == Reason::Tie) == (keep == move),
                  "only comparison value changes");
            const bool adopted = move < keep;
            const auto& s = run.schedule;
            const auto r = replay(c, s);
            check((d.reason == Reason::Moved) == adopted &&
                  s.plan.processor_for_task[4] == (adopted ? 0u : 2u) &&
                  s.reservations.size() == (adopted ? 1u : 2u) &&
                  s.reservations[0].hops[0].start_time_s == 2 && s.start_times[3] == 3 &&
                  s.start_times[4] == (adopted ? 2 : 6), "only original winning trial committed");
            check(r.makespan_s == (adopted ? std::max(11, 3 + t) : 5 + t),
                  "independent complete replay");
        }
    }
}

void isolation_and_limits() {
    for (int d = 1; d <= 4; ++d) {
        const auto c = step45::competition(false, d, 12);
        const auto run = plan(c, Rule::Joint);
        const auto& x = decision(run, 4);
        check(x.reason == (d == 1 ? Reason::NoReversal : d == 2 ? Reason::Tie : Reason::Moved),
              "fit, tie and gain on two processors");
        if (d > 1) {
            check(x.comparison->keep.corrected.x_s == 9 + d &&
                  x.comparison->keep.corrected.join_s == 6 + d, "shared slot follows J");
        }
    }
    using B = step51::Boundary;
    auto expect = [](const Case& c, Reason why) {
        const auto run = plan(c, Rule::Joint);
        const auto& d = decision(run, 4);
        if (d.reason != why) {
            throw std::runtime_error(c.name + " unexpected reason " +
                                     std::to_string(static_cast<int>(d.reason)));
        }
        if (!d.comparison) {
            rejects<std::invalid_argument>([&] {
                local_placement_control(c.dag, c.ps, c.net, c.costs(), 4);
            }, "cannot force a rejected placement");
        }
    };
    expect(step51::boundary(B::Simultaneous), Reason::EqualRequest);
    expect(step51::boundary(B::Infeasible), Reason::LocalInfeasible);
    expect(step51::boundary(B::ThirdRequest), Reason::MultipleCompetitors);
    expect(step51::boundary(B::Busy), Reason::NoGain);
    expect(step51::boundary(B::Collision), Reason::SlotConflict);
    expect(step45::competition(true, 3, 24, 30), Reason::Tie);
    expect(step45::busy_slot(), Reason::NotSingleInputExit);
    const auto busy = plan(step51::boundary(B::Busy), Rule::JoinOnly);
    check(decision(busy, 4).reason == Reason::Tie &&
          decision(busy, 4).comparison->keep.corrected.join_s == 10, "busy slot masks delay");

    auto c = step51::boundary(B::Suffix);
    const auto s = plan(c, Rule::Joint);
    const auto& p = *decision(s, 4).comparison;
    check(p.keep.score == 13 && p.local.score == 11 && s.schedule.scheduling_order.back() == 5 &&
          s.schedule.start_times[5] == 11 && replay(c, s.schedule).makespan_s == 15,
          "later task makes a locally beneficial choice worse");
    const auto full = plan(c, Rule::Disabled);
    check(replay(c, full.schedule).makespan_s == 13 && full.schedule.start_times[5] == 2,
          "Full keeps the slot free for the suffix");
}

void renumbered_and_multihop() {
    // X 现在编号 0，两台快机排在慢机之前，时间整体缩半。
    Case c;
    c.ps.add_processor(6, 50, 1);
    c.ps.add_processor(6, 50, 1);
    c.ps.add_processor(2, 100, 0);
    c.net.add_node("source");
    c.net.add_node("target");
    c.net.add_link(0, 1, 2, 0);
    c.net.add_link(1, 0, 2, 0);
    c.bandwidth = 2;
    for (int work : {9, 24, 6, 1, 1}) c.dag.add_task(work, work == 1 ? 100 : 10);
    c.dag.add_dependency(4, 0, 3);
    c.dag.add_dependency(4, 3, 0);
    c.dag.add_dependency(3, 1, 1);
    c.dag.add_dependency(2, 1, 2);
    const auto r = plan(c, Rule::Joint);
    const auto& d = decision(r, 0);
    check(d.reason == Reason::Moved && d.default_processor == 1 && d.comparison->join == 1 &&
          d.comparison->local.trial.processor_id == 2 && d.comparison->local.score == 5.5 &&
          d.comparison->keep.score == 6.5 && replay(c, r.schedule).makespan_s == 5.5,
          "renumbered tasks and fractional times");
    c.net = NetworkTopology{};
    for (const auto* name : {"source", "target", "switch"}) c.net.add_node(name);
    c.net.add_link(0, 2, 4, 0);
    c.net.add_link(2, 1, 4, 0);
    const auto multi = plan(c, Rule::Joint);
    check(decision(multi, 0).reason == Reason::NotOneHop, "multihop fallback");
    const auto full = plan(c, Rule::Disabled);
    identical(full.schedule, replay(c, full.schedule), multi.schedule, replay(c, multi.schedule));
}

void differential() {
    std::size_t n = 0;
    step51::for_each_case([&](const Case& c) {
        ++n;
        const auto full = FullTcaHeftScheduler{}.schedule(c.dag, c.ps, c.net, c.costs());
        const auto base = replay(c, full);
        const auto off = plan(c, Rule::Disabled);
        check(off.decisions.empty(), "disabled must bypass all projections");
        identical(full, base, off.schedule, replay(c, off.schedule));
        for (auto rule : {Rule::Joint, Rule::XOnly, Rule::JoinOnly, Rule::PlannedOrder,
                          Rule::IgnoreSlots}) {
            const auto r = plan(c, rule);
            check(r.schedule.scheduling_order == full.scheduling_order &&
                  r.decisions.size() == c.dag.tasks().size(), "unchanged task order");
            std::optional<TaskId> moved;
            for (const auto& d : r.decisions) {
                if (d.reason == Reason::Moved) {
                    check(!moved, "development fixtures have at most one move");
                    moved = d.task;
                }
            }
            const auto sim = replay(c, r.schedule);
            if (moved) {
                const auto probe = local_placement_control(c.dag, c.ps, c.net, c.costs(), *moved);
                identical(probe, replay(c, probe), r.schedule, sim);
            } else {
                identical(full, base, r.schedule, sim);
            }
        }
    });
    check(n == 129, "complete development set");
}
}  // namespace

int main() try {
    six_pairs();
    compare_scores();
    isolation_and_limits();
    renumbered_and_multihop();
    differential();
    return 0;
} catch (const std::exception& e) {
    std::cerr << e.what() << '\n';
    return 1;
}
