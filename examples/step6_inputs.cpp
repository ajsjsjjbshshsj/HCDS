#include "step6_cases.h"
#include "step52_cases.h"

#include <iomanip>
#include <iostream>
#include <limits>

namespace {
using namespace step6;

// Serialize only the modeled input. Exclude labels, seeds and hand-written placements.
// Row order fixes IDs, adjacency order, parallel links and deterministic tie breaks.
std::string canonical(const Case& c) {
    std::ostringstream s;
    s << std::setprecision(std::numeric_limits<double>::max_digits10);
    s << c.ps.size() << ' ' << c.net.node_count() << ' ' << c.net.link_count()
      << ' ' << c.dag.tasks().size() << ' ' << edge_count(c);
    for (std::size_t i = 0; i < c.ps.size(); ++i) {
        const auto& p = c.ps.get_processor(i);
        s << ' ' << p.compute_speed_mi_per_s << ' ' << p.memory_capacity_mb << ' ' << p.network_node_id;
    }
    for (std::size_t i = 0; i < c.net.link_count(); ++i) {
        const auto& l = c.net.get_link(i);
        s << ' ' << l.from << ' ' << l.to << ' ' << l.bandwidth_bytes_per_s << ' ' << l.latency_s;
    }
    for (const auto& t : c.dag.tasks()) s << ' ' << t.workload_mi << ' ' << t.memory_demand_mb;
    for (const auto& t : c.dag.tasks()) {
        for (const auto& e : c.dag.adjacency()[t.id]) s << ' ' << t.id << ' ' << e.to << ' ' << e.data_size_bytes;
    }
    return s.str();
}

void input_row(const Input& input) {
    const auto& c = input.c;
    if (input.family == "B") validate_sync(c, input.shape, input.rounds);
    const auto ratio = measured_ccr(c);
    if (!c.dag.is_acyclic() || (input.target && std::abs(ratio / input.target - 1) >= 0.01)) {
        throw std::logic_error("invalid graph or CCR at " + c.name);
    }
    std::cout << c.name << ',' << (input.seed >= 6100 ? "dev" : "holdout") << ','
              << input.family << ',' << input.shape << ',' << input.topology << ',' << input.rounds
              << ',' << input.seed << ',' << input.target << ',' << ratio << ',' << c.ps.size()
              << ',' << c.dag.tasks().size() << ',' << edge_count(c) << ',' << c.net.link_count()
              << ',' << c.bandwidth << ',' << canonical(c) << '\n';
}
}  // namespace

int main() try {
    std::cout << std::setprecision(std::numeric_limits<double>::max_digits10)
              << "case,split,family,shape,topology,rounds,seed,target,ccr,processors,tasks,edges,links,rank_bandwidth,payload\n";
    auto old = [](const Case& c) { std::cout << c.name << ",legacy,,,,,,,,,,,,," << canonical(c) << '\n'; };
    step51::for_each_case(old);
    using P = step52::Probe;
    for (auto p : {P::Capacity, P::MultiHop, P::Gap, P::Tie}) old(step52::probe(p));
    step52::generated([&](const Case& c, unsigned) { old(c); });
    for (unsigned seed : {6100u, 6101u}) for_seed(seed, input_row);
    for (unsigned seed = 0; seed < 10; ++seed) for_seed(seed, input_row);
    return 0;
} catch (const std::exception& e) {
    std::cerr << e.what() << '\n';
    return 1;
}
