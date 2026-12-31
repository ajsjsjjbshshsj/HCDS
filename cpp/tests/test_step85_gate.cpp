#include "adaptive_gate.h"
#include "step84_cases.h"
#include "step85_design.h"
#include "verify_pruning.h"
#include "hcds/simulator.h"

#include <iostream>

namespace {
using namespace hcds;
using test::check;
using L = PruningLevel;

void feature_boundaries() {
    std::vector<IntervalCalendar> old(2);
    std::vector<unsigned char> marks(2);
    detail::BoundedPosition pos{1, 2};
    pos.lower = 10;
    pos.inputs.push_back({{{0, 1}, {0}, 1}, 3, 1});
    old[0].insert(1, 3);
    check(detail::feature_bin(pos, 10, old, marks) == 0, "half-open release");
    check(detail::feature_bin(pos, 12, old, marks) == 1, "duration boundary");
    check(detail::feature_bin(pos, 18, old, marks) == 2, "slack boundary");
    check(detail::feature_bin(pos, detail::up(18), old, marks) == 3, "slack above boundary");
    pos.inputs.push_back({{{1}, {}, 0}, 0, 1});
    check(detail::feature_bin(pos, 10, old, marks) == 16, "zero-hop route");
    pos.inputs.push_back(pos.inputs.front());
    old[0].insert(5, 6);
    check(detail::feature_bin(pos, 10, old, marks) == 44 && !marks[0], "shared tail or mark leak");
    pos.inputs.resize(1);
    check(detail::feature_bin(pos, 10, old, marks) == 8, "stale marks");
    pos.inputs.resize(5, pos.inputs.front());
    check(detail::feature_bin(pos, 20, old, marks) == 63, "maximum bin");
}

void pressure() {
    NetworkTopology net;
    net.add_node("a");
    net.add_node("b");
    const auto id = net.add_link(0, 1, 1, 0);
    IntervalCalendar slot;
    std::vector<IntervalCalendar> links(net.link_count());
    detail::BoundedPosition pos{1, 1};
    pos.lower = 4;
    pos.inputs.push_back({{{0, 1}, {id}, 2}, 1, 2});
    check(!detail::pressure_curve(pos, 6, net, slot, links).envelope, "low pressure");
    links[id].insert(0, 1);
    check(!detail::pressure_curve(pos, 6, net, slot, links).envelope, "touching old interval");
    links[id].insert(1, 2);
    const auto peak = detail::pressure_curve(pos, 6, net, slot, links);
    check(peak.envelope && !peak.shared, "old interval not counted");
    detail::PruningPass pass(L::Pressure, true, net.link_count());
    auto r = pass.screen(1, pos, 6, net, slot, links);
    check(r.on1 && !r.on2 && !r.proof && r.action == Screening::Evaluated,
          "peak alone cannot prove a loss");
    // One ULP outside the incumbent must never trigger a policy.
    pos.lower = detail::up(6);
    r = pass.screen(1, pos, 6, net, slot, links);
    check(r.action == Screening::NumericFallback && r.bin1 == -1, "unsafe numeric feature");
    pos.lower = 0;
    pos.fallback = Screening::ZeroFallback;
    r = pass.screen(1, pos, 6, net, slot, links);
    check(r.action == Screening::ZeroFallback && !r.on1 && r.bin2 == -1, "zero fallback");
}

void local(bool tie) {
    const auto c = step84::local_overload(tie);
    const auto full = FullTcaHeftScheduler{}.schedule(c.dag, c.ps, c.net, c.costs());
    const auto base = Simulator{}.run(c.dag, c.ps, c.net, full.plan);
    for (std::size_t i = 7; i < step85::levels.size(); ++i) {
        const auto mode = step85::levels[i];
        const auto result = SpTcaHeftScheduler{}.schedule(c.dag, c.ps, c.net, c.costs(), mode, true);
        const auto sim = Simulator{}.run(c.dag, c.ps, c.net, result.schedule.plan);
        if (mode == L::Shadow) test::identical(full, base, result.schedule, sim);
        else test::verify_pruning(full, base, result, sim);
        const auto& r = result.audit.back();
        check(r.task == c.join && r.processor == 3 && r.incumbent_s == 12, "wrong test prefix");
        if (mode == L::Pressure || mode == L::Always)
            check(r.on1 && r.on2 && r.subwindow != tie, "incorrect pressure witness");
        if (tie) check(!r.proof && result.schedule.plan.processor_for_task[c.join] == 3,
                       "lost lower-ID tie");
    }
}
}  // namespace

int main() try {
    feature_boundaries();
    pressure();
    local(false);
    local(true);
    return 0;
} catch (const std::exception& e) {
    std::cerr << e.what() << '\n';
    return 1;
}
