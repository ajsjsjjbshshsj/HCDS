#include "step86_cases.h"
#include "step84_cases.h"
#include "verify_pruning.h"
#include "hcds/simulator.h"

#include <iostream>

namespace {
using namespace hcds;
using test::check;
using L = PruningLevel;

void verify(const step45::Case& c, bool cache, bool local) {
    const auto costs = c.costs();
    const auto full = FullTcaHeftScheduler{}.schedule(c.dag, c.ps, c.net, costs, {true,cache});
    const auto base = Simulator{}.run(c.dag, c.ps, c.net, full.plan);
    auto run = [&](L level, PlanningWork& stats) {
        auto result = SpTcaHeftScheduler{}.schedule(c.dag,c.ps,c.net,costs,level,true,{true,cache,&stats});
        test::verify_pruning(full, base, result, Simulator{}.run(c.dag, c.ps, c.net, result.schedule.plan));
        return result;
    };
    PlanningWork a,b,d,e,f;
    const auto tight = run(L::Tight,a), packed = run(L::Packed,b), fast = run(L::Fast,d);
    const auto single = run(L::Single,e), relax = run(L::Relax,f);
    test::identical_trials(tight.schedule,packed.schedule);
    check(b.peak_bytes > a.peak_bytes && b.windows == 0 && b.subwindow == 0 &&
          a.calendar_queries == b.calendar_queries && a.envelopes == b.envelopes &&
          a.trial_hops == b.trial_hops && b.peak_bytes <= d.peak_bytes, "preparation not isolated");
    if (local) {
        check(!packed.audit.back().proof && d.windows > 0, "packed should not scan");
        check(fast.audit.back().subwindow == (full.plan.processor_for_task[c.join] == 4),
              "wrong local proof or lost tie");
    }
    bool extra = false;
    for (std::size_t i = 0; i < single.audit.size(); ++i) {
        const auto& x = single.audit[i];
        const auto& y = relax.audit[i];
        check(x.bin1 == y.bin1 && (!x.on1 || y.on1) && y.bin2 == -1 && !y.on2 &&
              x.incumbent_s == y.incumbent_s, "support ablation changed another control");
        extra |= !x.on1 && y.on1;
    }
    if (!local) check(extra, "no thin bin exercised");
}
}  // namespace

int main() try {
    for (bool cached : {false,true}) {
        verify(step84::local_overload(true),cached,true);
        verify(step84::local_overload(false),cached,true);
        verify(step86::inputs::synthetic(100,16,86001u,8,"middle","burst").c,cached,false);
    }
    return 0;
} catch (const std::exception& e) {
    std::cerr << e.what() << '\n';
    return 1;
}
