#include "p3.hpp"
#include "p4.hpp"
#include "p2.hpp"
#include "judge.hpp"

#include <algorithm>
#include <cstdint>
#include <ctime>
#include <iostream>
#include <random>
#include <sstream>
#include <stdexcept>
#include <string>
#include <tuple>
#include <vector>

namespace {
using namespace hw40;

void require(bool ok, const char* message) {
    if (!ok) throw std::runtime_error(message);
}

Problem parse(const std::string& data) {
    std::istringstream in(data);
    return read_case(in);
}

struct Result {
    std::int64_t value = 0;
    // Record the submission round too. Starting at the same time does not imply
    // that the decision was announced with the same information available.
    using Decision = std::tuple<int, int, int, int, int>;
    std::vector<Decision> prefix, tail;
};

template<class Solver, class Options>
Result run(const Problem& full, Options options, bool leaves_only = false) {
    Problem visible;
    visible.count = full.count;
    visible.capacity = full.capacity;
    visible.concurrency = full.concurrency;
    visible.requests.reserve(full.count + 1);
    Solver solver(visible, options);
    Schedule judge(full);
    Result result;
    std::vector<int> home(full.count + 1);
    int next = 1;
    int t = full.requests[next].arrival;
    for (;;) {
        while (next <= full.count && full.requests[next].arrival == t) {
            visible.requests.push_back(full.requests[next++]);
            const auto& nodes = visible.requests.back().kernels;
            visible.kernel_count += int(nodes.size()) - 1;
            for (const auto& k : nodes) visible.total_duration += k.duration;
        }
        auto& log = visible.all_arrived() ? result.tail : result.prefix;
        for (const auto& l : solver.step(t)) {
            judge.submit(t, l);
            log.emplace_back(t, l.id, l.node, l.start, l.gpu);
            if (leaves_only && !visible.requests[l.id].kernels[l.node].outputs.empty()) {
                if (!home[l.id]) home[l.id] = l.gpu;
                require(l.gpu == home[l.id], "P3.1 moved an internal kernel");
            }
        }
        if (visible.all_arrived()) break;
        // Match live.hpp: an arrival always wakes the scheduler, even if no
        // completion or deferred source release is due yet.
        const int event = solver.next_change(t);
        const int arrival = full.requests[next].arrival;
        t = event > t ? std::min(event, arrival) : arrival;
    }
    require(judge.done() && solver.done(), "incomplete final round");
    result.value = judge.evaluate().cost();
    return result;
}

SearchBudget unlimited() {
    return SearchBudget(500, []() -> std::clock_t { return 0; });
}

void compare(const Problem& p) {
    const Result original = run<P2>(p, P2Options(P2Mode::Search, unlimited()));
    auto best = original.value;
    for (auto mode : {P3Mode::Leaves, P3Mode::Split, P3Mode::Dynamic}) {
        const auto candidate = run<P3>(p, P3Options(mode, unlimited()), mode == P3Mode::Leaves);
        require(candidate.prefix == original.prefix, "tail search changed a submitted decision");
        require(candidate.value <= best, "lost a better complete schedule");
        best = candidate.value;
    }
    // A different online prefix cannot be undone at the last arrival.
    const P3Options options(P3Mode::Online, unlimited());
    const auto first = run<P3>(p, options);
    const auto migrated = run<P4>(p, unlimited());
    require(migrated.prefix == first.prefix && migrated.tail == first.tail,
            "P4 changed a P3.4 decision under an identical clock");
    const auto again = run<P3>(p, options);
    require(first.prefix == again.prefix && first.tail == again.tail, "unstable online plan");
    if (p.requests[1].arrival == p.requests.back().arrival) {
        require(first.value <= best, "single-batch online regression");
    }
}

void cross_card() {
    // Two siblings competing for one slot can run in parallel. The remote
    // destination fits exactly one copy while the source still holds both.
    const auto fork = parse("1 2 1 2 1  0 1  1 3 2  1 10 10  1 2 1  1 3 1");
    require(run<P3>(fork, P3Options(P3Mode::Leaves, unlimited()), true).value == 23,
            "did not move a leaf to an idle card");
    const auto join = parse("1 2 1 4 4  0 1  1 4 4  1 10 10 1  1 2 1  1 3 1  2 4 1  3 4 1");
    require(run<P3>(join, P3Options(P3Mode::Leaves, unlimited()), true).value == 45,
            "unexpected leaf-only join span");
    require(run<P3>(join, P3Options(P3Mode::Split, unlimited())).value == 25,
            "could not join inputs produced on different cards");

    // Simultaneously starting both roots fits, but their intermediate
    // allocations then block each other. An incomplete trial must never win.
    compare(parse("2 1 2 10  0 2  1 3 2  1 1 1  1 2 6  2 3 4"
                  "  2 3 2  1 1 1  1 2 4  2 3 6"));
}

Problem generate(int seed) {
    std::mt19937 rng(seed);
    const int cards = 1 + int(rng() % 5);
    const int slots = 1 + int(rng() % 3);
    const int batch = seed % 4 == 0 ? 12 : 1 + int(rng() % 4);
    std::ostringstream jobs;
    int largest = 1, t = 0;
    for (int id = 1; id <= 12; ++id) {
        if ((id - 1) % batch == 0) {
            if (id != 1) t += 1 + int(rng() % 11);
            jobs << ' ' << t << ' ' << std::min(batch, 13 - id);
        }
        const int n = 1 + int(rng() % 12);
        int total = 0;
        std::vector<std::tuple<int, int, int>> edges;
        for (int v = 2; v <= n; ++v) {
            const int parent = 1 + int(rng() % (v - 1));
            for (int u = 1; u < v; ++u) {
                if (u == parent || rng() % 6 == 0) {
                    const int size = int(rng() % 8);
                    edges.emplace_back(u, v, size);
                    total += size;
                }
            }
        }
        largest = std::max(largest, total);
        jobs << ' ' << id << ' ' << n << ' ' << edges.size();
        for (int v = 1; v <= n; ++v) jobs << ' ' << 1 + rng() % 10;
        for (const auto& [u, v, size] : edges) jobs << ' ' << u << ' ' << v << ' ' << size;
    }
    // Largest job exactly fills GPU 1 under full reservation. In some cases
    // other cards fit very little, and in others many cards tie for first.
    std::ostringstream header;
    header << "12 " << cards << ' ' << slots;
    for (int g = 1; g <= cards; ++g) {
        header << ' ' << (seed % 3 == 0 ? largest : std::max(1, largest / g));
    }
    return parse(header.str() + jobs.str());
}

void skipped_ticks_at_cutoff() {
    const auto full = parse("2 1 1 1 0 1 1 2 1 1 1 1 2 1 8 1 2 2 1 1 1 1 2 1");
    Problem visible;
    visible.count = 2;
    visible.capacity = full.capacity;
    visible.concurrency = 1;
    P3 solver(visible, P3Options(P3Mode::Online, SearchBudget(0)));
    Schedule judge(full);
    for (int i = 1; i <= 2; ++i) {
        visible.requests.push_back(full.requests[i]);
        visible.kernel_count += 2;
        visible.total_duration += 2;
        const int t = full.requests[i].arrival;
        for (const auto& l : solver.step(t)) judge.submit(t, l);
    }
    require(judge.done() && judge.evaluate().last == 11, "missed tick broke fallback");
}

void timeouts() {
    // Cut the same search at different clock reads, including after issuing
    // cross-card work but before admitting later arrivals.
    const auto p = parse("3 2 1 4 4  0 1  1 4 4  1 10 10 1  1 2 1  1 3 1  2 4 1  3 4 1"
                         "  3 1  2 3 2  3 2 1  1 2 2  2 3 2"
                         "  7 1  3 3 2  1 4 3  1 2 1  1 3 2");
    // Stop the migrated engine before any trial, mid-search, or after issuing
    // cross-card decisions. Each suffix must pass independent replay.
    for (int ticks : {-1, 0, 1, 10, 100, 500, 1000, 3000, 10000}) {
        auto cutoff = [ticks]() mutable -> std::clock_t {
            if (ticks < 0) return -1;
            if (!ticks) return CLOCKS_PER_SEC;
            --ticks;
            return 0;
        };
        run<P4>(p, SearchBudget(500, cutoff));
    }
    for (auto mode : {P3Mode::Dynamic, P3Mode::Online}) {
        int total = 0;
        run<P3>(p, P3Options(mode, SearchBudget(500, [&]() -> std::clock_t {
            ++total;
            return 0;
        })));
        require(total > 1, "search did not check CPU time");
        for (int i = 0; i < 32; ++i) {
            int available = total * i / 32;
            run<P3>(p, P3Options(mode, SearchBudget(500, [&]() -> std::clock_t {
                return available-- > 0 ? 0 : CLOCKS_PER_SEC;
            })));
        }
        run<P3>(p, P3Options(mode, SearchBudget(500, []() -> std::clock_t { return -1; })));
    }
}
}  // namespace

int main() {
    int seed = -1;
    try {
        cross_card();
        skipped_ticks_at_cutoff();
        timeouts();
        for (seed = 0; seed < 240; ++seed) compare(generate(seed));
    } catch (const std::exception& e) {
        std::cerr << "seed=" << seed << " " << e.what() << '\n';
        return 1;
    }
    return 0;
}
