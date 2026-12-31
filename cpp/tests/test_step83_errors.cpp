#include "compare_schedules.h"
#include "hcds/simulator.h"
#include "hcds/sp_tca_heft_scheduler.h"

#include <string>

namespace {
using namespace hcds;
using test::check;

struct Case {
    Dag dag;
    ProcessorSet ps;
    NetworkTopology net;

    void processor(double speed, double memory) {
        ps.add_processor(speed, memory, net.add_node("endpoint"));
    }

    StaticCommunicationCosts costs() const {
        // Keep the rank calculation finite independently of the physical routes.
        const auto n = ps.size();
        return {std::vector<std::vector<double>>(n, std::vector<double>(n, 1)),
                std::vector<double>(n, 0)};
    }
};

template<class Error, class Action>
void expect(Action run, const char* message) {
    try {
        run();
    } catch (const Error& error) {
        check(error.what() == std::string(message), "unexpected source of scheduling error");
        return;
    }
    throw std::runtime_error(std::string("missing error: ") + message);
}

template<class Error = std::overflow_error>
void compare_error(const Case& c, const char* message) {
    const auto costs = c.costs();
    for (bool cache : {false, true}) {
        for (bool audit : {false, true}) {
            PlanningWork work;
            const PlanningOptions opts{audit, cache, audit ? &work : nullptr};
            expect<Error>([&] { FullTcaHeftScheduler{}.schedule(c.dag, c.ps, c.net, costs, opts); },
                          message);
            for (bool pre : {false, true}) {
                for (bool stop : {false, true}) {
                    expect<Error>([&] {
                        FrontierScheduler{}.schedule(c.dag, c.ps, c.net, costs, pre, stop, audit, opts);
                    }, message);
                }
            }
        }
    }
}

// All endpoints in these fixtures fail the global certificate. Full and the
// frontier must attempt the same inputs, including hops before a failed route.
void compare_fallback(const Case& c, bool repeated = false) {
    const auto costs = c.costs();
    for (bool cache : {false, true}) {
        PlanningWork ref;
        const auto full = FullTcaHeftScheduler{}.schedule(c.dag, c.ps, c.net, costs, {true, cache, &ref});
        const auto base = Simulator{}.run(c.dag, c.ps, c.net, full.plan);
        if (repeated) {
            // Two joins each query 1->0 (absent), 0->1, 0->2, 1->2 (absent).
            check(ref.queries == 8 && ref.hits == (cache ? 4u : 0u) && ref.trial_hops == 4,
                  "the fixture must exercise repeated unreachable lookups and failed trials");
        }
        for (bool pre : {false, true}) {
            for (bool stop : {false, true}) {
                PlanningWork work;
                const auto actual = FrontierScheduler{}.schedule(
                    c.dag, c.ps, c.net, costs, pre, stop, true, {true, cache, &work});
                const auto sim = Simulator{}.run(c.dag, c.ps, c.net, actual.schedule.plan);
                test::identical(full, base, actual.schedule, sim);
                check(actual.audit.size() == full.completed_trials &&
                      actual.schedule.completed_trials == full.completed_trials &&
                      actual.counts.unsafe == full.completed_trials &&
                      actual.counts.evaluated == full.completed_trials, "unreachable counted as completed");
                for (const auto& row : actual.audit) {
                    check(!row.certified && row.action == Screening::NumericFallback &&
                          !row.checks && !row.initial_s && !row.lower_bound_s, "unsafe pruning");
                }
                check(work.queries == ref.queries && work.searches == ref.searches &&
                      work.entries == ref.entries && work.hits == ref.hits &&
                      work.trial_hops == ref.trial_hops && !work.partial_hops && !work.prepared_hops,
                      "fallback changed route lookups or skipped a trial hop");
            }
        }
    }
}

// The source is pinned to P0. P0 also gives a strict incumbent for the child
// before P1 is tried, so an unchecked pre-route bound could hide the error.
Case losing_remote(double source = 1, double child = 2, double bytes = 1, double speed = 0.5) {
    Case c;
    c.processor(1, 2);
    c.processor(speed, 1);
    c.dag.add_task(source, 2);
    c.dag.add_task(child, 1);
    c.dag.add_dependency(0, 1, bytes);
    c.net.add_link(1, 0, 1, 0);
    return c;
}

constexpr auto lost_clock = "positive duration cannot advance simulation clock";

void losing_errors() {
    auto service = losing_remote(1, 2, 1e20);
    service.net.add_link(0, 1, 1e-300, 0);
    compare_error(service, "link service time overflow");

    auto path = losing_remote();
    path.net.add_node("detour");
    path.net.add_link(0, 1, 1, 1.5e308);
    path.net.add_link(0, 2, 1, 1e308);
    path.net.add_link(2, 0, 1, 1e308);
    compare_error(path, "route time overflow");

    auto sum = losing_remote(1e308, 1e293);
    sum.net.add_link(0, 1, 1, 1e308);
    compare_error(sum, "simulation time overflow");

    auto precision = losing_remote(1e20, 1e6);
    precision.net.add_link(0, 1, 1, 0);
    compare_error(precision, lost_clock);

    // Task 1 pins a transfer to P2 and occupies 0->3 up to 2e20. Task 2
    // has an incumbent on P1 near 1.5e20. P2's first hop now ends near
    // 3e20 and proves a loss, but the next 20000 s cannot advance the clock
    // there (spacing 65536). Without the wait it would advance at 1e20.
    Case delayed;
    for (int memory : {1, 2, 3}) delayed.processor(1, memory);
    delayed.net.add_node("switch");
    delayed.net.add_link(0, 1, 1, 1.5e20);
    delayed.net.add_link(0, 3, 1, 1e20);
    delayed.net.add_link(3, 2, 1, 0);
    delayed.net.add_link(1, 0, 1, 0);
    delayed.net.add_link(2, 0, 1, 0);
    delayed.dag.add_task(1, 1);
    delayed.dag.add_task(2e6, 3);
    delayed.dag.add_task(1e6, 2);
    delayed.dag.add_dependency(0, 1, 1e20);
    delayed.dag.add_dependency(0, 2, 20000);
    compare_error(delayed, lost_clock);
}

Case joins(bool huge) {
    Case c;
    c.processor(1, 2);
    c.processor(1, 1);
    c.processor(1.0 / 32, 1);
    c.net.add_link(0, 1, 1, huge ? 1e7 : 0);
    c.net.add_link(0, 2, 1, 0);
    c.dag.add_task(huge ? 1e20 : 100, 2);
    // Keep its average rank lower than task 0 even on the 32x slower P2.
    c.dag.add_task(huge ? 5e18 : 5, 1);
    for (TaskId i = 2; i < 4; ++i) {
        c.dag.add_task(huge ? 1e6 : 1, 1);
        c.dag.add_dependency(0, i, 1);
        c.dag.add_dependency(1, i, 1);
    }
    return c;
}

void unreachable() {
    // P2 must process the first hop before discovering no route for input 1.
    compare_error(joins(true), lost_clock);
    compare_fallback(joins(false), true);

    // Full rejects P1 before attempting its unit computation at 1e20.
    // Evaluating g(F,w) before checking the certificate would spuriously throw.
    compare_fallback(losing_remote(1e20, 1e6, 1, 1e6));

    Case none;
    none.processor(2, 1);
    none.processor(1, 2);
    none.dag.add_task(1, 1);
    none.dag.add_task(1, 2);
    none.dag.add_dependency(0, 1, 1);
    compare_error<std::domain_error>(none, "unreachable input on every memory-feasible processor for task 1");
}

}  // namespace

int main() try {
    losing_errors();
    unreachable();
    return 0;
} catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
}
