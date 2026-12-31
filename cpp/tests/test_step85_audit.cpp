#include "step85_audit.h"
#include "step84_cases.h"
#include "step52_cases.h"
#include "hcds/simulator.h"

#include <sstream>

namespace {
using namespace hcds;
using test::check;
using L = PruningLevel;

std::size_t method(L level) {
    const auto& levels = step85::levels;
    return static_cast<std::size_t>(std::find(levels.begin(), levels.end(), level) - levels.begin());
}

struct Audit {
    step45::Case c;
    TcaHeftResult full;
    SimulationResult base;
    std::vector<SpTcaHeftResult> refs;

    explicit Audit(step45::Case input, bool cache = false)
        : c(std::move(input)),
          full(FullTcaHeftScheduler{}.schedule(c.dag, c.ps, c.net, c.costs())),
          base(Simulator{}.run(c.dag, c.ps, c.net, full.plan)), refs(step85::levels.size()) {
        for (std::size_t m = method(L::Tight); m < refs.size(); ++m) {
            refs[m] = SpTcaHeftScheduler{}.schedule(c.dag, c.ps, c.net, c.costs(),
                                                    step85::levels[m], true, {true, cache});
            if (m < method(L::Single)) {
                const auto sim = Simulator{}.run(c.dag, c.ps, c.net, refs[m].schedule.plan);
                std::ostringstream discard;
                step84::audit_positions(discard, c, full, base, refs[m], sim, step85::names[m]);
            }
        }
    }

    std::string run(L level) const {
        const auto m = method(level);
        const auto sim = Simulator{}.run(c.dag, c.ps, c.net, refs.at(m).schedule.plan);
        std::ostringstream out;
        step85::audit_positions(out, c, full, base, refs, sim, m);
        std::istringstream csv(out.str());
        const std::string header = step85::position_header;
        const auto width = std::count(header.begin(), header.end(), ',');
        const auto& fixed = refs[method(L::Tight)].audit;
        auto missing = std::count_if(fixed.begin(), fixed.end(), [](const auto& r) { return r.checks == 2; });
        for (std::string line; std::getline(csv, line); --missing)
            check(std::count(line.begin(), line.end(), ',') == width, "wrong adaptive CSV width");
        check(!missing, "wrong number of first-stage opportunities");
        return out.str();
    }

    template<class Mutate>
    void reject(L level, Mutate mutate) const {
        auto copy = *this;
        mutate(copy.refs[method(level)]);
        test::rejects<std::runtime_error>([&] { copy.run(level); }, "accepted altered Step 8.5 audit");
    }
};

void boundary_windows() {
    for (bool tie : {false, true}) {
        const Audit a(step84::local_overload(tie)), cached(a.c, true);
        for (std::size_t m = method(L::Single); m < a.refs.size(); ++m) {
            const auto policy = step85::levels[m];
            const auto result = a.run(policy);
            check(!result.empty() && cached.run(policy) == result, "route cache changed adaptive evidence");
            const auto& r = a.refs[m].audit.back();
            check(r.processor == 3 && r.incumbent_s == 12 && r.lower_bound_s == 11 && r.bin1 == 37,
                  "incorrect feature bin or access order");
            check(a.refs[m].schedule.plan.processor_for_task.at(a.c.join) == (tie ? 3u : 4u),
                  "lost smaller-ID tie winner");
            check(r.subwindow == (!tie && r.on2) && bool(r.proof) == r.subwindow,
                  "decision replaced an actual overload check");
            // 局部密度分别为 13/9 与 10/9，两案均应触发压力检查，只有前者过载。
            if (policy == L::Always || policy == L::Pressure)
                check(r.on1 && r.on2, "missing forced or high-density check");
            if (policy == L::Never) {
                check(!r.on1 && !r.on2 && r.bin2 == -1, "force-off issued a check");
                check(result.find(tie ? ",37,0,0,-1,0,0,0\n" : ",37,0,0,-1,0,1,0\n") !=
                      std::string::npos, "skipped opportunity lost in audit");
            }
            if (policy == L::Shadow) test::identical_trials(a.full, a.refs[m].schedule);
        }
    }
    const Audit gap(step52::probe(step52::Probe::Gap));
    gap.run(L::Always);
    const auto& row = gap.refs[method(L::Always)].audit.back();
    check(row.on1 && row.proof && !row.subwindow && row.bin2 == -1 && !row.on2,
          "second stage reached after strict first-stage cut");
}

void reject_mutations() {
    const Audit a(step84::local_overload(false));
    a.reject(L::Always, [](auto& s) { s.audit.back().bin1 = 32; });
    a.reject(L::Always, [](auto& s) { s.audit.back().on1 = false; });
    a.reject(L::Always, [](auto& s) { s.audit.back().on2 = false; });
    a.reject(L::Always, [](auto& s) { s.audit.back().proof.value().available_upper_s -= 0.5; });
    a.reject(L::Always, [](auto& s) { s.audit.back().incumbent_s = 11; });
    a.reject(L::Always, [](auto& s) { s.audit.back().subwindow = false; });
    a.reject(L::Never, [](auto& s) { s.audit.back().bin2 = s.audit.back().bin1; });
    a.reject(L::Never, [](auto& s) { s.audit.back().on1 = true; });
    a.reject(L::Single, [](auto& s) { s.audit.front().bin1 = 0; });
    a.reject(L::Random, [](auto& s) { auto& r = s.audit.back(); r.on1 = !r.on1; });
    a.reject(L::Pressure, [](auto& s) { s.audit.back().on2 = false; });
    a.reject(L::Multi, [](auto& s) { auto& r = s.audit.back(); r.on1 = !r.on1; });
    a.reject(L::Multi, [](auto& s) { ++s.schedule.reservations.front().hops.front().finish_time_s; });
    a.reject(L::Shadow, [](auto& s) { s.schedule.trials.back().pop_back(); });
    a.reject(L::Shadow, [](auto& s) { auto& r = s.audit.back(); r.on1 = !r.on1; });
    a.reject(L::Shadow, [](auto& s) { ++s.counts.by_lower_bound; });
    const auto m = method(L::Multi);
    auto sim = a.base;
    ++sim.transfers.front().hops.front().waiting_time_s;
    std::ostringstream out;
    test::rejects<std::runtime_error>([&] {
        step85::audit_positions(out, a.c, a.full, a.base, a.refs, sim, m);
    }, "accepted different replay");
}

void fallback_and_history() {
    step45::Case adjacent;
    adjacent.name = "adjacent";
    adjacent.ps.add_processor(1, 1, adjacent.net.add_node("single"));
    adjacent.ps.add_processor(std::nextafter(1.0, 0.0), 1, 0);
    adjacent.dag.add_task(1, 1);
    adjacent.dag.add_task(0, 1);
    adjacent.dag.add_dependency(0, 1, 0);
    const Audit edge(std::move(adjacent));
    const Audit history(step52::layered(5202, 8, 8, true, true));
    for (std::size_t m = method(L::Single); m < history.refs.size(); ++m) {
        const auto policy = step85::levels[m];
        check(edge.run(policy).empty(), "zero or uncertain candidate reached adaptive gate");
        check(!history.run(policy).empty(), "no adaptive visits in shared-link graph");
    }
    const auto& rows = history.refs[method(L::Always)].audit;
    check(std::any_of(rows.begin(), rows.end(), [](const auto& r) {
        return r.bin1 >= 0 && (r.bin1 & 8);
    }), "old reservations were not exercised");
}
}  // namespace

int main() try {
    boundary_windows();
    reject_mutations();
    fallback_and_history();
    return 0;
} catch (const std::exception& e) {
    std::cerr << e.what() << '\n';
    return 1;
}
