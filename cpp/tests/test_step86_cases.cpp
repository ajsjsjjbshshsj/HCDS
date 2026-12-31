#include "step86_cases.h"
#include "test_support.h"
#include "workload_ccr.h"

#include <iostream>
#include <tuple>

namespace {
using test::check;
using step86::Input;

struct Totals {
    double work = 0, bytes = 0;
    std::size_t edges = 0;
};

Totals inspect(const Input& x) {
    Totals t;
    for (const auto& node : x.c.dag.tasks()) {
        t.work += node.workload_mi;
        for (const auto& edge : x.c.dag.adjacency().at(node.id)) {
            t.bytes += edge.data_size_bytes;
            ++t.edges;
        }
    }
    return t;
}

void verify_matrix(const std::vector<Input>& rows) {
    std::set<std::string> names;
    std::map<std::string, std::set<std::pair<std::string, std::string>>> crossed;
    std::map<unsigned, Totals> budgets;
    std::set<std::size_t> processors, sizes;
    std::set<double> targets;
    bool joint = false;
    std::map<std::string, std::set<std::pair<std::string, double>>> originals;
    for (const auto& x : rows) {
        check(names.insert(x.c.name).second, "duplicate case name");
        const auto n = x.c.dag.tasks().size(), p = x.c.ps.size();
        const auto t = inspect(x);
        check(x.actual > 0 && std::isfinite(x.actual), "missing actual CCR");
        if (x.target) check(std::abs(x.target - x.actual) < 1e-9, "target CCR mismatch");
        if (n <= 250 && p <= 8) {
            const auto independent = workloads::ccr(x.c, t.edges);
            check(independent && std::abs(*independent - x.actual) < 1e-10 * x.actual,
                  "CCR differs from original workload rule");
        }
        if (x.primary) {
            check(x.family == "join" && n == 100 && p == 8 && !x.target && x.latency == 0,
                  "wrong primary configuration");
            check(crossed[x.group].insert({x.arrival, x.topology}).second, "repeated factor");
            auto baseline = budgets.emplace(x.seed, t).first->second;
            check(t.work == baseline.work && t.bytes == baseline.bytes, "work or payload changed");
        }
        if (x.family == "public") {
            check(!x.primary && p == 8 && x.seed == 0, "public stratum");
            check(originals[x.group].insert({x.topology, x.target}).second, "duplicate public variant");
        }
        if (x.family == "join" && x.seed == 86001 && x.degree == 16 && x.arrival == "burst" &&
            x.topology == "middle" && x.speed == "mixed" && !x.latency) {
            if (x.target) targets.insert(x.target);
            else {
                if (p == 8) sizes.insert(n);
                if (n == 100) processors.insert(p);
                joint |= n == 1000 && p == 64;
            }
        }
    }
    check(budgets.size() == 2 && crossed.size() == 10, "incomplete seed or degree coverage");
    for (const auto& entry : crossed) check(entry.second.size() == 6, "missing primary pair");
    for (const auto& entry : originals) check(entry.second.size() == 4, "missing public variant");
    check(originals.size() == 4, "missing public graph");
    check(sizes == std::set<std::size_t>{50, 100, 250, 500, 1000} &&
          processors == std::set<std::size_t>{4, 8, 16, 32, 64} && joint, "missing scale");
    check(targets == std::set<double>{.1, 1, 2.5, 5, 10}, "missing CCR");
}

void topology() {
    using step86::inputs::synthetic;
    for (const std::string net : {"direct", "last", "middle"}) {
        const auto x = synthetic(100, 16, 86001, 8, net, "burst");
        const auto& graph = x.c.net;
        const auto a = graph.find_route(0, 7, 1048576);
        const auto b = graph.find_route(1, 7, 1048576);
        check(a && b && a->estimated_time_s == .0625 && b->estimated_time_s == .0625,
              "uncontended service changed");
        check((a->links.back() == b->links.back()) == (net != "direct"), "terminal sharing");
        if (net == "middle") {
            const auto other = graph.find_route(5, 7, 1048576);
            check(other && a->links.size() == 3 && a->links[1] == b->links[1] &&
                  a->links[1] != other->links[1], "middle sharing");
        }
    }
    const auto r2 = synthetic(100, 16, 86001, 8, "rack2", "burst");
    const auto rotated = synthetic(100, 16, 86001, 8, "rack2", "burst", "mixed", "striped");
    const auto reversed = synthetic(100, 16, 86001, 8, "rack2", "burst", "reverse");
    check(r2.c.net.find_route(0, 1, 1024)->links.size() == 2 &&
          rotated.c.net.find_route(0, 1, 1024)->links.size() == 4 &&
          reversed.c.net.find_route(0, 1, 1024)->links.size() == 2, "layout not isolated");
    check(r2.c.ps.get_processor(0).compute_speed_mi_per_s !=
          reversed.c.ps.get_processor(0).compute_speed_mi_per_s, "speed not isolated");
    const auto failed = step86::rejected();
    check(failed.size() == 1 && failed[0].actual > failed[0].target &&
          failed[0].reason == "latency_floor_above_target", "missing infeasible target");
    test::rejects<std::invalid_argument>([] { step86::inputs::joins(50, 3, true, 1); },
                                        "non-power join degree");
}

void public_errors() {
    const std::string header = "2 1\n3 2\n4 1\n";
    for (const auto& sample : {header, header + "0 1 -1", header + "2 1 5", header + "0 1 2.3",
                               header + "0 1 1\nx", header + "0 1 3 4",
                               std::string("2 2\n3 2\n4 1\n0 1 2\n1 0 3"),
                               std::string("2 1\n3 100001\n4 1\n0 1 3")}) {
        test::rejects<std::invalid_argument>([&] {
            std::istringstream stream(sample);
            step86::inputs::parse_public(stream);
        }, "bad public record accepted");
    }
    std::istringstream ok(header + "1 0 0\n");
    const auto dag = step86::inputs::parse_public(ok);
    check(dag.topological_order().front() == 1 && dag.adjacency()[1].front().data_size_bytes == 0,
          "reversed or lost zero-data precedence");
}
}  // namespace

int main(int argc, char** argv) try {
    check(argc == 2, "usage: step86_cases PUBLIC_DIR");
    public_errors();
    topology();
    verify_matrix(step86::cases(argv[1]));
    std::cout << "verified controlled and public Step 8.6 workloads\n";
    return 0;
} catch (const std::exception& e) {
    std::cerr << e.what() << '\n';
    return 1;
}
