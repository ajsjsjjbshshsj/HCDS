#include "hcds/simulator.h"
#include "step52_cases.h"
#include "verify_pruning.h"

#include <cmath>
#include <tuple>

namespace {
using namespace hcds;
using namespace test;
using step45::Case;
using step52::Probe;
using Level = PruningLevel;

constexpr Level levels[] = {Level::Disabled, Level::Ordered, Level::NoQueue,
                            Level::Capacity, Level::SlotDeadline};
constexpr PlanningOptions modes[] = {{true, false}, {false, false}, {true, true}, {false, true}};

auto counts(const PruningCounts& v) {
    return std::tie(v.feasible, v.evaluated, v.zero_fallback, v.numeric_fallback,
                    v.by_lower_bound, v.by_capacity, v.by_slot);
}

void compare_modes(const Case& c) {
    const auto costs = c.costs();
    const auto full = FullTcaHeftScheduler{}.schedule(c.dag, c.ps, c.net, costs);
    const auto replay = [&](const TcaHeftResult& result) {
        return Simulator{}.run(c.dag, c.ps, c.net, result.plan);
    };
    const auto base = replay(full);
    auto check_result = [&](const TcaHeftResult& expected, const TcaHeftResult& result,
                            PlanningOptions opt) {
        identical_commits(full, result);
        identical_replay(base, replay(result));
        check(result.completed_trials == trial_count(expected), "wrong complete trial count");
        if (opt.keep_trials) identical_trials(expected, result);
        else check(result.trials.empty() && result.trials.capacity() == 0, "allocated trial rows");
    };
    for (const auto opt : modes) {
        check_result(full, FullTcaHeftScheduler{}.schedule(c.dag, c.ps, c.net, costs, opt), opt);
    }
    for (const auto level : levels) {
        const auto ref = SpTcaHeftScheduler{}.schedule(c.dag, c.ps, c.net, costs, level, true);
        if (level == Level::Disabled) {
            identical(full, base, ref.schedule, replay(ref.schedule));
            check(ref.audit.empty(), "disabled pruning should not audit");
        } else {
            verify_pruning(full, base, ref, replay(ref.schedule));
        }
        for (const auto opt : modes) {
            for (bool audit : {false, true}) {
                const auto sp = SpTcaHeftScheduler{}.schedule(
                    c.dag, c.ps, c.net, costs, level, audit, opt);
                check_result(ref.schedule, sp.schedule, opt);
                check(counts(sp.counts) == counts(ref.counts) &&
                      sp.counts.evaluated == sp.schedule.completed_trials &&
                      sp.counts.feasible == trial_count(full), "mode changed screening counts");
                check(sp.audit.size() == (audit ? ref.audit.size() : 0), "wrong audit size");
                for (std::size_t i = 0; i < sp.audit.size(); ++i) {
                    const auto& row = sp.audit[i];
                    const auto& orig = ref.audit[i];
                    check(row.task == orig.task && row.processor == orig.processor &&
                          row.lower_bound_s == orig.lower_bound_s && row.incumbent_s == orig.incumbent_s &&
                          row.action == orig.action && row.checks == orig.checks, "audit diverged");
                }
            }
        }
    }
}

void screening_stages() {
    bool reached[5]{};
    for (auto kind : {Probe::Capacity, Probe::Gap, Probe::MultiHop, Probe::Tie}) {
        const auto c = step52::probe(kind);
        compare_modes(c);
        const auto sp = SpTcaHeftScheduler{}.schedule(
            c.dag, c.ps, c.net, c.costs(), Level::SlotDeadline, true, {false, true});
        if (kind == Probe::Tie) {
            check(sp.schedule.plan.processor_for_task[c.join] == 4, "late tie did not win");
        }
        for (const auto& row : sp.audit) {
            check(row.checks <= 4, "invalid stage");
            reached[row.checks] = true;
            if (!row.incumbent_s) check(!row.checks, "checks before first upper bound");
            if (row.action == Screening::LowerBound) check(row.checks == 1, "lower stage");
            if (row.action == Screening::Capacity) check(row.checks == 2, "capacity stage");
            if (row.action == Screening::SlotDeadline) check(row.checks == 4, "tight stage");
        }
    }
    for (bool seen : reached) check(seen, "missing stage coverage");
}

template<class Error>
void reject_modes(const Case& c) {
    for (const auto opt : modes) {
        rejects<Error>([&] { FullTcaHeftScheduler{}.schedule(c.dag, c.ps, c.net, c.costs(), opt); },
                       "Full changed error behavior");
        for (const auto level : levels) {
            rejects<Error>([&] {
                SpTcaHeftScheduler{}.schedule(c.dag, c.ps, c.net, c.costs(), level, false, opt);
            }, "SP changed error behavior");
        }
    }
}

void parallel_links_and_isolation() {
    Case c;
    c.ps.add_processor(10, 1, 0);
    c.ps.add_processor(1, 2, 1);
    c.ps.add_processor(1, 2, 2);
    c.dag.add_task(10, 1);
    // 两条平行链路的代价在 2 bytes 相等。每种大小都使用两次。
    const auto larger = std::nextafter(2.0, inf);
    for (double bytes : {2.0, larger, 2.0, larger}) {
        const auto dst = c.dag.add_task(1, 2);
        c.dag.add_dependency(0, dst, bytes);
    }
    reject_modes<std::out_of_range>(c);
    c.net.add_node("source");
    c.net.add_node("target");
    c.net.add_node("unreachable");
    reject_modes<std::domain_error>(c);
    c.net.add_link(0, 1, 1, 0);
    c.net.add_link(0, 1, 2, 1);
    compare_modes(c);
    const auto run = [&] {
        return FullTcaHeftScheduler{}.schedule(c.dag, c.ps, c.net, c.costs(), {false, true});
    };
    const auto first = run();
    check(first.completed_trials == 7 && first.reservations.size() == 4, "unreachable counted");
    for (const auto& tr : first.reservations) {
        const LinkId expected = tr.data_size_bytes == 2 ? 0 : 1;
        check(tr.route_links == std::vector<LinkId>{expected}, "parallel route changed");
    }
    // 相同端点与大小，在同一拓扑对象上新增更快链路。上次规划不能污染本次。
    const auto fast = c.net.add_link(0, 1, 10, 0);
    compare_modes(c);
    const auto second = run();
    for (const auto& tr : second.reservations) {
        check(tr.route_links == std::vector<LinkId>{fast}, "stale route");
    }
    c.dag.add_task(1, 3);
    reject_modes<std::domain_error>(c);
}
}  // namespace

int main() try {
    screening_stages();
    parallel_links_and_isolation();
    compare_modes(step45::competition(true, 3, 24));
    return 0;
} catch (const std::exception& e) {
    std::cerr << e.what() << '\n';
    return 1;
}
