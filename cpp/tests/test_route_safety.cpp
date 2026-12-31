#include "route_safety.h"
#include "simulation_time.h"
#include "test_support.h"

using namespace hcds;
using detail::RouteSafety;
using test::check;
using test::rejects;

namespace {

Dag dependency(double bytes = 1) {
    Dag dag;
    dag.add_task(1, 1);
    dag.add_task(1, 1);
    dag.add_dependency(0, 1, bytes);
    return dag;
}

ProcessorSet pair_on(NetworkNodeId second) {
    ProcessorSet ps;
    ps.add_processor(1, 1, 0);
    ps.add_processor(1, 1, second);
    return ps;
}

NetworkTopology endpoints() {
    NetworkTopology net;
    net.add_node("A");
    net.add_node("B");
    return net;
}

void directed_reachability() {
    const auto dag = dependency();
    const auto ps = pair_on(1);
    auto net = endpoints();
    net.add_node("switch");
    net.add_node("isolated");
    net.add_link(0, 2, 2, 0);
    net.add_link(2, 1, 1, 0);
    net.add_link(2, 1, 1, 0);
    check(!RouteSafety(dag, ps, net).certified(1, 1, 1), "missing return path");
    net.add_link(1, 0, 1, 0);
    check(RouteSafety(dag, ps, net).certified(1, 1, 1), "only processor endpoints need paths");

    auto reverse_only = endpoints();
    reverse_only.add_link(1, 0, 1, 0);
    check(!RouteSafety(dag, ps, reverse_only).certified(1, 1, 1), "missing outward path");
    check(!RouteSafety(dag, pair_on(2), reverse_only).certified(1, 1, 1), "invalid endpoint");
}

void no_remote_service() {
    const auto net = endpoints();
    const RouteSafety shared(dependency(), pair_on(0), net);
    const RouteSafety zero(dependency(0), pair_on(1), net);
    check(shared.certified(2, 1, 1), "coincident endpoints use a zero-hop path");
    check(zero.certified(2, 1, 1), "zero bytes do not require a path");
    check(!zero.certified(2, 0, 1), "zero computation stays with Full");
    check(!shared.certified(1e20, 1, 1), "even a local task can lose a positive duration");
    check(!shared.certified(test::inf, 1, 1) && !shared.certified(0, test::inf, 1),
          "non-finite timing");
}

void unrelated_relaxation() {
    auto net = endpoints();
    net.add_node("detour");
    net.add_link(0, 1, 1, 1.5e308);
    net.add_link(1, 0, 1, 0);
    net.add_link(0, 2, 1, 1e308);
    net.add_link(2, 0, 1, 1e308);
    // The direct route has a finite cost. Before returning it, Dijkstra checks
    // an edge back to its source, and the tentative distance overflows.
    check(std::isfinite(net.get_link(0).service_time_s(1)), "finite direct edge");
    rejects<std::overflow_error>([&] { net.find_route(0, 1, 1); }, "overflow off the shortest path");
    check(!RouteSafety(dependency(), pair_on(1), net).certified(1, 1, 1), "off-path overflow");

    auto unused = endpoints();
    unused.add_link(0, 1, 1, 0);
    unused.add_link(1, 0, 1, 0);
    unused.add_node("isolated");
    unused.add_link(2, 0, 1e-300, 0);
    check(unused.find_route(0, 1, 1e20).has_value(), "unused edge does not break Full");
    check(!RouteSafety(dependency(1e20), pair_on(1), unused).certified(1, 1, 1),
          "extreme unused edge must cause fallback without throwing");
}

void time_range() {
    auto net = endpoints();
    net.add_link(0, 1, 1, 0);
    net.add_link(1, 0, 1, 0);
    const RouteSafety safety(dependency(), pair_on(1), net);
    rejects<std::overflow_error>([] { detail::finish_time(1e20, 1); }, "swallowed hop");
    check(!safety.certified(1e20, 1e10, 1), "use prefix maximum, including unrelated slots");
    check(!safety.certified(1, 1e308, 1), "possible bound overflow");
    check(!safety.certified(0, 1, std::numeric_limits<std::size_t>::max()), "hop count overflow");

    // With M=2 and k=4 the spacing at B=8 is 2^-49. A longer serial
    // envelope (three inputs, k=8) doubles this threshold.
    const double ulp = std::ldexp(1.0, -49);
    const double above = std::nextafter(ulp, 1.0);
    check(!safety.certified(1, ulp, 1) && safety.certified(1, above, 1), "strict spacing guard");
    check(!safety.certified(1, above, 3), "account for all preceding hops");

    auto mixed = dependency();
    mixed.add_task(1, 1);
    mixed.add_dependency(2, 1, 1e-20);
    check(!RouteSafety(mixed, pair_on(1), net).certified(1, 1, 2), "smallest positive message");
    net.add_link(0, 1, 1e300, 0);
    check(!RouteSafety(dependency(1e-100), pair_on(1), net).certified(0, 1, 1), "zero service");
}

void rounding_mode() {
#ifdef FE_DOWNWARD
    auto net = endpoints();
    net.add_link(0, 1, 1, 0);
    net.add_link(1, 0, 1, 0);
    const auto dag = dependency();
    const auto ps = pair_on(1);
    const RouteSafety nearest(dag, ps, net);
    const auto initial = std::fegetround();
    check(std::fesetround(FE_DOWNWARD) == 0, "change rounding mode");
    const bool changed = nearest.certified(1, 1, 1);
    const RouteSafety downward(dag, ps, net);
    check(std::fesetround(initial) == 0, "restore rounding mode");
    check(!changed && !downward.certified(1, 1, 1), "check rounding at construction and use");
#endif
}

}  // namespace

int main() try {
    directed_reachability();
    no_remote_service();
    unrelated_relaxation();
    time_range();
    rounding_mode();
    return 0;
} catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
}
