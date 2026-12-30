#include "compare_schedules.h"
#include "hcds/placement_controls.h"
#include "hcds/simulator.h"
#include "step6_cases.h"

#include <set>

namespace {
using namespace hcds;
using namespace test;

void controls() {
    auto c = step45::competition(true, 3, 24);
    const auto costs = c.costs();
    const auto full = FullTcaHeftScheduler{}.schedule(c.dag, c.ps, c.net, costs);
    const auto base = Simulator{}.run(c.dag, c.ps, c.net, full.plan);
    const auto obs = inspect_full_prefixes(c.dag, c.ps, c.net, costs, PlacementRule::Joint);
    identical(full, base, obs.schedule, Simulator{}.run(c.dag, c.ps, c.net, obs.schedule.plan));
    check(obs.decisions.back().reason == PlacementReason::Moved, "wrong fixed-prefix decision");
    const auto no_rank = full_topological_control(c.dag, c.ps, c.net, costs);
    check(no_rank.scheduling_order == c.dag.topological_order() &&
          no_rank.scheduling_order != full.scheduling_order, "stable topological order");
    rejects<std::invalid_argument>([&] {
        inspect_full_prefixes(c.dag, c.ps, c.net, costs, PlacementRule::Disabled);
    }, "disabled inspection");
    c = step45::competition(false, 1, 12);
    const auto regular = JointPlacementScheduler{}.schedule(c.dag, c.ps, c.net, c.costs());
    const auto shared = JointPlacementScheduler{}.schedule(
        c.dag, c.ps, c.net, c.costs(), PlacementRule::SharedOnly);
    check(regular.decisions.back().projections == 0 && shared.decisions.back().projections == 2,
          "relaxed trigger must check disjoint transmissions");
    const auto& pair = shared.decisions.back().comparison.value();
    check(pair.corrected_join.finish_time_s == pair.planned_join.finish_time_s,
          "relaxed trigger manufactured contention");
}

void designs() {
    using namespace step6;
    std::set<std::string> names;
    std::size_t a = 0, b = 0, probe = 0;
    for_seed(6100, [&](const Input& input) {
        const auto& c = input.c;
        check(names.insert(c.name).second && c.dag.is_acyclic(), "duplicated id or cyclic input");
        const auto ratio = measured_ccr(c);
        if (input.target) check(std::abs(ratio / input.target - 1) < 0.01, "CCR misses target");
        if (input.family == "A") ++a;
        else if (input.family == "B") {
            ++b;
            validate_sync(c, input.shape, input.rounds);
            auto broken = c;
            broken.dag.add_task(1, 1);
            rejects<std::runtime_error>([&] { validate_sync(broken, input.shape, input.rounds); },
                                        "wrong participant count accepted");
        } else ++probe;
    });
    check(a == 48 && b == 32 && probe == 8, "incomplete factorial design");
}
}  // namespace

int main() try {
    controls();
    designs();
    return 0;
} catch (const std::exception& e) {
    std::cerr << e.what() << '\n';
    return 1;
}
