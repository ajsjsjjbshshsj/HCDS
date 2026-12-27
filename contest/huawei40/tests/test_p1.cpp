#include "balanced.hpp"
#include "baseline.hpp"
#include "judge.hpp"

#include <iostream>
#include <random>
#include <sstream>
#include <stdexcept>
#include <string>

namespace {
using namespace hw40;

void require(bool value, const std::string& msg) {
    if (!value) throw std::runtime_error(msg);
}

Problem parse(const std::string& s) {
    std::istringstream input(s);
    return read_case(input);
}

void placement() {
    // Two small requests can use either card, but a visible third graph needs
    // the entire larger card. Reservations must change during the same round.
    const auto batch = parse("3 2 2 10 4 0 3 1 2 1 5 5 1 2 2 "
                             "2 2 1 5 5 1 2 2 3 2 1 5 5 1 2 10");
    const auto protected_plan = Balanced(batch).step(0);
    require(protected_plan.size() == 3 && protected_plan[0].id == 3 &&
            protected_plan[0].gpu == 1 && protected_plan[1].gpu == 2 &&
            protected_plan[2].gpu == 2, "preserve last large card");
    require(Balanced(batch, false).step(0).size() == 2, "unprotected control");

    // At t=8 the partially run chain has only 2 steps left. With B=1 the
    // other card just received 4 units, so request 3 must queue on GPU 2.
    const auto partial = parse("3 2 1 50 50 0 1 1 2 1 9 1 1 2 1 "
                               "8 2 2 2 1 2 2 1 2 1 3 2 1 1 1 1 2 1");
    Balanced solver(partial);
    require(solver.step(0).at(0).gpu == 2, "deterministic tie");
    require(solver.next_change(0) == 9, "time until completion");
    require(solver.step(8).at(0).gpu == 1, "other card idle");
    const auto next = solver.step(9);
    require(next.size() == 1 && next[0].id == 3 && next[0].gpu == 2 &&
            next[0].start == 10, "partial work or FIFO wrong");

    // A card with two short requests is full. An idle slot takes priority over
    // the lower total work on the full card.
    const auto slots = parse("4 2 2 20 20 0 4 1 2 1 1 1 1 2 1 2 2 1 8 8 1 2 1 "
                             "3 2 1 1 1 1 2 1 4 2 1 1 1 1 2 1");
    const auto all = Balanced(slots).step(0);
    require(all.size() == 4 && all[1].id == 4 && all[1].gpu == 1, "available slot");
}

Problem generate(int seed) {
    std::mt19937 rng(seed);
    const int k = 1 + seed % 4;
    std::ostringstream text;
    text << "12 " << k << ' ' << 1 + rng() % 4 << ' ';
    for (int g = 0; g < k; ++g) text << 80 - 17 * g << ' ';
    for (int i = 0; i < 4; ++i) {
        text << 3 * i << " 3 ";
        for (int j = 1; j <= 3; ++j) {
            const int n = 2 + rng() % 8;
            std::ostringstream edges;
            int count = 0;
            for (int v = 2; v <= n; ++v) {
                const int parent = 1 + rng() % (v - 1);
                for (int u = 1; u < v; ++u) {
                    if (u == parent || rng() % 4 == 0) {
                        edges << u << ' ' << v << ' ' << 1 + rng() % 2 << ' ';
                        ++count;
                    }
                }
            }
            text << i * 3 + j << ' ' << n << ' ' << count << ' ';
            for (int v = 1; v <= n; ++v) text << 1 + rng() % 9 << ' ';
            text << edges.str();
        }
    }
    return parse(text.str());
}

void differential(int seed) {
    const auto p = generate(seed);
    Schedule plan(p);
    Balanced solver(p);
    Baseline control(p, Mode::Safe);
    std::vector<int> card(p.count + 1);
    for (int t = 0; t < p.deadline() && !solver.done(); ++t) {
        const auto batch = solver.step(t);
        if (p.capacity.size() == 2) {
            const auto expected = control.step(t);
            require(expected.size() == batch.size(), "one-card launch count");
            for (std::size_t i = 0; i < batch.size(); ++i) {
                const auto& a = batch[i];
                const auto& b = expected[i];
                require(std::tie(a.id, a.node, a.gpu, a.start) ==
                        std::tie(b.id, b.node, b.gpu, b.start), "one-card decision");
            }
        }
        for (const auto& l : batch) {
            if (card[l.id] == 0) card[l.id] = l.gpu;
            require(card[l.id] == l.gpu, "request split across cards");
            plan.submit(t, l);
        }
    }
    require(plan.evaluate().last <= p.deadline(), "finish bound");
}

}  // namespace

int main() {
    int seed = -1;
    try {
        placement();
        for (seed = 0; seed < 200; ++seed) differential(seed);
    } catch (const std::exception& e) {
        std::cerr << "seed=" << seed << " " << e.what() << '\n';
        return 1;
    }
    return 0;
}
