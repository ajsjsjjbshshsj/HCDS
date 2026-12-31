#include "step84_audit.h"
#include "step84_cases.h"
#include "step52_cases.h"
#include "hcds/simulator.h"

#include <sstream>

namespace {
using namespace hcds;
using test::check;
using step45::Case;
using L = PruningLevel;

struct Audit {
    Case c;
    TcaHeftResult full;
    SpTcaHeftResult sp;
    SimulationResult base, sim;

    explicit Audit(Case input, L level = L::Fast, bool cache = false)
        : c(std::move(input)), full(FullTcaHeftScheduler{}.schedule(c.dag, c.ps, c.net, c.costs())),
          sp(SpTcaHeftScheduler{}.schedule(c.dag, c.ps, c.net, c.costs(), level, true, {true, cache})),
          base(Simulator{}.run(c.dag, c.ps, c.net, full.plan)),
          sim(Simulator{}.run(c.dag, c.ps, c.net, sp.schedule.plan)) {}

    std::string run(const std::string& method = "fast") const {
        std::ostringstream out;
        step84::audit_positions(out, c, full, base, sp, sim, method);
        const std::string header = step84::position_header;
        const auto width = std::count(header.begin(), header.end(), ',');
        std::istringstream rows(out.str());
        std::string line;
        std::size_t count = 0;
        while (std::getline(rows, line)) {
            check(std::count(line.begin(), line.end(), ',') == width, "Step 8.4 schema mismatch");
            ++count;
        }
        check(count == c.ps.size() * c.dag.tasks().size(), "missing processor rows");
        return out.str();
    }

    template<class Mutate>
    void reject(Mutate mutate) const {
        auto other = *this;
        mutate(other);
        test::rejects<std::runtime_error>([&] { other.run(); }, "missed audit mutation");
    }
};

void check_local_overload() {
    const std::pair<L, const char*> variants[]{
        {L::Tight, "tight"}, {L::Suffix, "suffix"}, {L::Limited, "limited"},
        {L::Fast, "fast"}, {L::Propagate, "prop"}, {L::PropagateFast, "propfast"}};
    for (bool tie : {false, true}) {
        const auto c = step84::local_overload(tie);
        const auto slot = SpTcaHeftScheduler{}.schedule(c.dag, c.ps, c.net, c.costs(), L::SlotDeadline, true);
        check(slot.audit.back().action == Screening::Evaluated, "old single window cut local fixture");
        for (const auto& [level, name] : variants) {
            const Audit a(c, level);
            const auto rows = a.run(name);
            check(rows == Audit(c, level, true).run(name), "cache changed audit evidence");
            const auto& row = a.sp.audit.back();
            const auto& first = a.sp.audit[a.sp.audit.size() - 2];
            check(first.processor == 4 && first.lower_bound_s == 9 && row.processor == 3 &&
                  row.lower_bound_s == 11 && row.incumbent_s == 12, "wrong access order or U");
            const auto& trials = a.full.trials.at(c.join);
            check(trials.size() == 2 && trials.at(0).finish_time_s == (tie ? 12 : 13) &&
                  trials.at(1).finish_time_s == 12 &&
                  a.sp.schedule.plan.processor_for_task.at(c.join) == (tie ? 3u : 4u),
                  "overload or lower-ID tie yielded wrong winner");
            const bool cut = !tie && level != L::Tight && level != L::Propagate;
            check(row.subwindow == cut && row.action == (cut ? Screening::Capacity : Screening::Evaluated),
                  "wrong distinction between single and multiple windows");
            if (cut) {
                const auto& proof = row.proof.value();
                check(proof.link == 2 && proof.window_start_s == 7 && proof.window_end_s >= 10 &&
                      proof.demand_lower_s > proof.available_upper_s &&
                      rows.find(",0:1|1:1\n") != std::string::npos, "wrong local witness");
            }
        }
    }
}

void reject_mutations() {
    const Audit a(step84::local_overload(false));
    a.run();
    a.reject([](Audit& b) { b.sp.audit.back().proof->window_start_s += 0.25; });
    a.reject([](Audit& b) { b.sp.audit.back().proof->window_end_s -= 0.25; });
    a.reject([](Audit& b) { b.sp.audit.back().proof->latest_start_upper_s += 0.25; });
    a.reject([](Audit& b) { b.sp.audit.back().proof->available_upper_s -= 0.25; });
    a.reject([](Audit& b) { b.sp.audit.back().proof->demand_lower_s += 0.25; });
    a.reject([](Audit& b) { b.sp.audit.back().proof->link = 0; });
    a.reject([](Audit& b) { b.sp.audit.back().subwindow = false; });
    a.reject([](Audit& b) { b.sp.audit.back().incumbent_s = 11; });
    a.reject([](Audit& b) { b.sp.audit.back().checks = 1; });
    a.reject([](Audit& b) { b.sp.schedule.reservations.front().hops.front().start_time_s += 1; });
    a.reject([](Audit& b) { b.sim.transfers.front().hops.front().request_round = 123; });
    test::rejects<std::runtime_error>([&] { a.run("tight"); }, "accepted disabled subwindow");
    const Audit missed(step84::local_overload(false), L::Tight);
    test::rejects<std::runtime_error>([&] { missed.run(); }, "full endpoint pass missed the local overload");

    const Audit tie(step84::local_overload(true));
    tie.reject([&](Audit& b) {
        b.sp.audit.back() = a.sp.audit.back();
        auto& kept = b.sp.schedule.trials[b.c.join];
        kept.erase(kept.begin());
        --b.sp.counts.evaluated;
        --b.sp.schedule.completed_trials;
        ++b.sp.counts.by_capacity;
    });
}

void boundaries() {
    const auto gap = Audit(step52::probe(step52::Probe::Gap));
    gap.run();
    check(gap.sp.audit.back().proof && !gap.sp.audit.back().subwindow, "lost direct tight cut");

    Case c;
    c.name = "isolation";
    c.ps.add_processor(1, 2, c.net.add_node("origin"));
    c.ps.add_processor(1, 1, c.net.add_node("isolated"));
    c.dag.add_task(1, 2);
    c.dag.add_task(1, 1);
    c.dag.add_dependency(0, 1, 1);
    const auto rows = Audit(c).run();
    check(rows.find(",memory,") != std::string::npos && rows.find(",unreachable,") != std::string::npos,
          "infeasible positions counted as cuts");

    Case adjacent;
    adjacent.name = "adjacent";
    adjacent.ps.add_processor(1, 1, adjacent.net.add_node("single"));
    adjacent.ps.add_processor(std::nextafter(1.0, 0.0), 1, 0);
    adjacent.dag.add_task(1, 1);
    adjacent.dag.add_task(0, 1);
    adjacent.dag.add_dependency(0, 1, 0);
    const auto trace = Audit(adjacent).run();
    check(trace.find(",numeric,L,") != std::string::npos && trace.find(",zero,,") != std::string::npos,
          "missing neighboring-float or zero fallback");

    const auto layered = step52::layered(5202, 8, 8, true, true);
    Audit(layered).run();
    Audit(layered, L::PropagateFast).run("propfast");
}
}  // namespace

int main() try {
    check_local_overload();
    reject_mutations();
    boundaries();
    return 0;
} catch (const std::exception& e) {
    std::cerr << e.what() << '\n';
    return 1;
}
