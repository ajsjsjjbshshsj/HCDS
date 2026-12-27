#include "p2.hpp"
#include "judge.hpp"

#include <algorithm>
#include <iostream>
#include <random>
#include <sstream>
#include <stdexcept>
#include <string>
#include <tuple>

namespace {
using namespace hw40;
using Plan = std::vector<Launch>;

void require(bool ok, const char* message) {
    if (!ok) throw std::runtime_error(message);
}

Problem parse(const std::string& text) {
    std::istringstream in(text);
    return read_case(in);
}

bool same(const Plan& a, const Plan& b) {
    if (a.size() != b.size()) return false;
    for (std::size_t i = 0; i < a.size(); ++i) {
        const auto& x = a[i];
        const auto& y = b[i];
        if (std::tie(x.id, x.node, x.start, x.gpu) !=
            std::tie(y.id, y.node, y.start, y.gpu)) return false;
    }
    return true;
}

// Supply only visible arrivals. The independent judge knows the full graph,
// including tensor lifetimes that cross the last arrival boundary.
SearchStats check(const Problem& full, P2Mode mode, const SearchBudget& budget,
                  bool must_finish = true) {
    Problem p;
    p.capacity = full.capacity;
    p.concurrency = full.concurrency;
    p.count = full.count;
    P2 solver(p, P2Options(mode, budget));
    Balanced control(p);
    Schedule baseline(full), candidate(full);
    std::vector<int> home(p.count + 1);
    int next = 1;
    for (int t = 0; t <= full.requests.back().arrival; ++t) {
        while (next <= full.count && full.requests[next].arrival == t) {
            p.requests.push_back(full.requests[next++]);
            p.kernel_count += int(p.requests.back().kernels.size()) - 1;
            for (const auto& k : p.requests.back().kernels) p.total_duration += k.duration;
        }
        const auto batch = solver.step(t);
        Plan expected = control.step(t);
        if (p.all_arrived()) {
            int now = t;
            while (!control.done()) {
                now = control.next_change(now);
                require(now < p.deadline(), "unexpected P1.1 stall");
                const auto more = control.step(now);
                expected.insert(expected.end(), more.begin(), more.end());
            }
        }
        if (!p.all_arrived() || solver.stats().completed == 0 ||
            (mode == P2Mode::Search && solver.stats().chosen == solver.stats().baseline)) {
            require(same(batch, expected), "changed prefix, uncompleted trial or nonstable tie");
        }
        for (const auto& l : expected) baseline.submit(t, l);
        for (const auto& l : batch) {
            if (!home[l.id]) home[l.id] = l.gpu;
            require(l.gpu == home[l.id], "changed card after issuing a launch");
            candidate.submit(t, l);
        }
    }
    require(solver.done() && candidate.done(), "incomplete response");
    const auto old = baseline.evaluate();
    const auto result = candidate.evaluate();
    const auto& stats = solver.stats();
    require(stats.baseline == old.cost(), "incorrect baseline V");
    require(stats.chosen == result.cost(), "incorrect score across prefix");
    require(result.last <= full.deadline(), "past horizon");
    if (mode == P2Mode::Search) require(result.cost() <= old.cost(), "regression");
    if (must_finish) {
        require(!stats.cutoff, "unexpected cutoff");
        if (mode == P2Mode::Search) {
            require(stats.at_bound || stats.completed == 7, "skipped candidates");
        } else {
            require(stats.completed == 1, "ablation did not run");
        }
    }
    return stats;
}

Problem generate(int seed) {
    std::mt19937 rng(seed);
    const int cards = 1 + seed % 5;
    const int slots = 1 + int(rng() % 4);
    std::ostringstream s;
    s << "18 " << cards << " " << slots;
    for (int i = 0; i < cards; ++i) s << " " << (110 - 24 * i);
    const int batches = seed % 3 == 0 ? 1 : 6;
    for (int step = 0; step < batches; ++step) {
        s << " " << step * (1 + seed % 11) << " " << 18 / batches;
        for (int j = 1; j <= 18 / batches; ++j) {
            const int n = 1 + int(rng() % 11);
            std::vector<std::tuple<int, int, int>> edges;
            for (int v = 2; v <= n; ++v) {
                const int parent = 1 + int(rng() % (v - 1));
                for (int u = 1; u < v; ++u) {
                    if (u == parent || rng() % 5 == 0) edges.emplace_back(u, v, int(rng() % 3));
                }
            }
            s << " " << step * (18 / batches) + j << " " << n << " " << edges.size();
            for (int v = 1; v <= n; ++v) s << " " << 1 + rng() % 12;
            for (const auto& e : edges) {
                s << " " << std::get<0>(e) << " " << std::get<1>(e) << " " << std::get<2>(e);
            }
        }
    }
    return parse(s.str());
}

void timeouts() {
    const auto p = parse("2 1 1 2 0 2 1 2 1 9 1 1 2 1 2 2 1 1 1 1 2 1");
    bool interrupted = false, retained = false;
    for (int limit = 0; limit < 48; ++limit) {
        int calls = 0;
        const SearchBudget b(350, [&]() -> std::clock_t {
            return ++calls <= limit ? 0 : CLOCKS_PER_SEC;
        });
        const auto s = check(p, P2Mode::Search, b, false);
        if (!s.completed) require(s.chosen == 45, "cutoff lost fallback");
        if (s.attempted > s.completed) interrupted = true;
        if (s.cutoff && s.completed && s.chosen == 29) retained = true;
    }
    require(interrupted && retained, "missing cutoff coverage");
    const SearchBudget failure(350, []() -> std::clock_t { return -1; });
    require(check(p, P2Mode::Search, failure, false).chosen == 45, "unknown CPU time");
}

void wide_score(const SearchBudget& b) {
    // The sum of request latencies can exceed a signed 32-bit integer.
    std::ostringstream input;
    input << "2000 1 1 2000 0 2000";
    for (int i = 1; i <= 2000; ++i) input << " " << i << " 2 1 1000 1000 1 2 1";
    const auto result = check(parse(input.str()), P2Mode::Search, b);
    require(result.chosen > 2147483647LL, "score overflow");
}
}  // namespace

int main() {
    int seed = -1;
    try {
        const SearchBudget always(350, []() -> std::clock_t { return 0; });
        timeouts();
        wide_score(always);
        const auto chain = parse("1 1 1 1 0 1 1 2 1 2 2 1 2 1");
        const auto bound = check(chain, P2Mode::Search, always);
        require(bound.at_bound && bound.attempted == 0, "unnecessary search at bound");
        for (seed = 0; seed < 300; ++seed) {
            const auto p = generate(seed);
            const auto result = check(p, P2Mode::Search, always);
            for (auto mode : {P2Mode::Rebuild, P2Mode::Priority, P2Mode::Paths, P2Mode::Single}) {
                const auto variant = check(p, mode, always);
                require(result.chosen <= variant.chosen, "lost a better candidate");
            }
        }
    } catch (const std::exception& error) {
        std::cerr << "seed=" << seed << " " << error.what() << '\n';
        return 1;
    }
    return 0;
}
