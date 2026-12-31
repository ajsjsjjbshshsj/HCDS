#include "hcds/simulator.h"
#include "planning_routes.h"
#include "step83_design.h"
#include "step52_cases.h"
#include "verify_pruning.h"

#include <cmath>
#include <set>

namespace {
using namespace hcds;
using test::check;

void cache_keys() {
    NetworkTopology net;
    net.add_node("a");
    net.add_node("b");
    net.add_link(0, 1, 1, 0);
    net.add_link(0, 1, 2, 1);
    PlanningWork w;
    {
        detail::PlanningRoutes routes(net, true, &w);
        const double next = std::nextafter(2.0, test::inf);
        for (int i = 0; i < 2; ++i) {
            auto same = routes.find(0, 1, 2);
            check(same && same->links == std::vector<LinkId>{0}, "parallel tie");
            same->links.clear();
            check(routes.find(0, 1, next)->links == std::vector<LinkId>{1}, "exact message size");
            check(!routes.find(1, 0, 2), "reverse unreachable");
        }
        check(w.queries == 6 && w.searches == 3 && w.hits == 3 && w.entries == 3, "cache counters");
    }
    const auto fast = net.add_link(0, 1, 10, 0);
    net.add_link(1, 0, 10, 0);
    detail::PlanningRoutes fresh(net, true, &w);
    check(fresh.find(0, 1, 2)->links == std::vector<LinkId>{fast} &&
          fresh.find(1, 0, 2).has_value() && w.queries == 2 && w.hits == 0, "cross-call cache");
}

void before_route() {
    step45::Case c;
    c.ps.add_processor(10, 2, c.net.add_node("fast"));
    c.ps.add_processor(1, 1, c.net.add_node("slow"));
    c.net.add_link(0, 1, 10, 1);
    c.net.add_link(1, 0, 10, 1);
    c.dag.add_task(10, 2);
    c.dag.add_task(10, 1);
    c.dag.add_dependency(0, 1, 2);
    const auto full = FullTcaHeftScheduler{}.schedule(c.dag, c.ps, c.net, c.costs());
    for (bool pre : {false, true}) for (bool stop : {false, true})
        for (bool cache : {false, true}) for (bool keep : {false, true}) {
            PlanningWork w;
            const auto sp = FrontierScheduler{}.schedule(c.dag, c.ps, c.net, c.costs(), pre, stop,
                                                         true, {keep, cache, &w});
            test::identical_commits(full, sp.schedule);
            check(sp.schedule.trials.empty() != keep && sp.schedule.completed_trials == 2,
                  "detail or trial count");
            check(w.queries == (pre ? 0u : 1u) && w.prepared_hops == w.queries &&
                  !w.trial_hops && !w.partial_hops && !sp.counts.unsafe, "unexpected work");
            check(sp.audit.back().initial_s == 11 && sp.audit.back().incumbent_s == 2 &&
                  sp.counts.by_pre == (pre ? 1u : 0u) && sp.counts.by_lower_bound == (pre ? 0u : 1u),
                  "wrong exclusion stage");
        }
}

void contrasts() {
    std::set<std::pair<std::string, std::string>> pairs;
    for (const auto& pair : step83::comparisons()) {
        check(pair.a.detail == pair.b.detail, "mixed outputs");
        pairs.emplace(step83::label(pair.a), step83::label(pair.b));
    }
    check(pairs.size() == 68 && step83::comparisons().size() == pairs.size(), "pair design");
    for (const std::string name : {"basis", "pre", "stop", "both"}) {
        check(pairs.count({"full.light.cold", name + ".light.cold"}) &&
              pairs.count({name + ".detail.cold", name + ".detail.cache"}), "absent contrast");
    }
}
}  // namespace

int main() try {
    cache_keys();
    before_route();
    contrasts();
    return 0;
} catch (const std::exception& e) {
    std::cerr << e.what() << '\n';
    return 1;
}
