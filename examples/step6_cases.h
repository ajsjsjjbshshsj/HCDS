#pragma once

#include "workload_ccr.h"
#include <algorithm>
#include <cmath>
#include <random>
#include <sstream>

namespace step6 {
using step45::Case;
using hcds::TaskId;

struct Input {
    Case c;
    std::string family, shape, topology;
    unsigned seed;
    int rounds;
    double target;  // 0 denotes an unscaled diagnostic.
};

inline std::size_t edge_count(const Case& c) {
    std::size_t n = 0;
    for (const auto& row : c.dag.adjacency()) n += row.size();
    return n;
}

inline double measured_ccr(const Case& c) {
    const auto ratio = workloads::ccr(c, edge_count(c));
    if (!ratio) throw std::domain_error("undefined CCR for " + c.name);
    return *ratio;
}

inline Case cluster(int p, bool rack) {
    Case c;
    c.bandwidth = 1024;
    for (int i = 0; i < p; ++i) {
        c.net.add_node("p" + std::to_string(i));
        c.ps.add_processor(1 << (i % 4), 2 << (i % 3), i);
    }
    if (rack) {
        const auto r = c.net.add_node("rack0");
        c.net.add_node("rack1");
        for (int i = 0; i < p; ++i) {
            c.net.add_link(i, r + i % 2, 4096, 0);
            c.net.add_link(r + i % 2, i, 2048, 0);
        }
        c.net.add_link(r, r + 1, 512, 0);
        c.net.add_link(r + 1, r, 512, 0);
    } else {
        for (int i = 0; i < p; ++i) {
            for (int j = 0; j < p; ++j) {
                if (i != j) c.net.add_link(i, j, (i + j) % 2 ? 1024 : 2048, 0);
            }
        }
    }
    return c;
}

// All links have zero latency. Scale the whole edge set once before any scheduling.
// Round only message sizes to whole bytes and record the realized CCR separately.
inline Case scale(const Case& source, double factor) {
    Case c = source;
    c.dag = {};
    for (const auto& t : source.dag.tasks()) c.dag.add_task(t.workload_mi, t.memory_demand_mb);
    for (const auto& t : source.dag.tasks()) {
        for (const auto& e : source.dag.adjacency()[t.id]) {
            c.dag.add_dependency(t.id, e.to, std::max(1.0, std::round(e.data_size_bytes * factor)));
        }
    }
    return c;
}

inline void general(Case& c, const std::string& shape, unsigned seed) {
    std::mt19937 rng(seed);
    auto task = [&] {
        const auto work = 16 * (1 + rng() % 8);
        return c.dag.add_task(work, 1u << (rng() % 3));
    };
    auto edge = [&](TaskId a, TaskId b) {
        c.dag.add_dependency(a, b, 1024 * (1 + rng() % 8));
    };
    if (shape == "chain") {
        auto prev = task();
        for (int i = 1; i < 24; ++i) {
            const auto next = task();
            edge(prev, next);
            prev = next;
        }
    } else if (shape == "fork") {
        // Internal joins feed subsequent waves. Side outputs are single-input exits.
        auto root = task();
        for (int wave = 0; wave < 4; ++wave) {
            std::vector<TaskId> branches;
            for (int i = 0; i < 6; ++i) {
                branches.push_back(task());
                edge(root, branches.back());
            }
            root = task();
            for (auto b : branches) edge(b, root);
            const auto x = task();
            edge(branches[rng() % branches.size()], x);
        }
    } else {
        constexpr int width = 12;
        for (int layer = 0; layer < 7; ++layer) {
            for (int i = 0; i < width; ++i) {
                const auto dest = task();
                if (!layer) continue;
                const auto first = rng() % width;
                const auto degree = 1 + rng() % 8;
                for (unsigned k = 0; k < degree; ++k) {
                    edge((layer - 1) * width + (first + k) % width, dest);
                }
            }
        }
    }
}

// Each logical participant consumes the preceding barrier and contributes once.
// All processors permitted by the model remain available to every scheduler.
inline void sync_graph(Case& c, bool tree, int rounds, unsigned seed) {
    std::mt19937 rng(seed);
    TaskId barrier = 0;
    for (int round = 0; round < rounds; ++round) {
        const auto bytes = 1024 * (2 + rng() % 7);
        std::vector<TaskId> participants;
        for (int i = 0; i < 8; ++i) {
            const auto v = c.dag.add_task(16 * (1 + rng() % 8), 2);
            if (round) c.dag.add_dependency(barrier, v, bytes);
            participants.push_back(v);
        }
        if (tree) {
            std::vector<TaskId> partial;
            for (int i = 0; i < 2; ++i) {
                const auto r = c.dag.add_task(8 * (1 + rng() % 4), 2);
                partial.push_back(r);
                for (int j = 0; j < 4; ++j) c.dag.add_dependency(participants[4 * i + j], r, bytes);
            }
            participants = std::move(partial);
        }
        barrier = c.dag.add_task(8 * (1 + rng() % 4), 2);
        for (auto v : participants) c.dag.add_dependency(v, barrier, bytes);
    }
}

inline void validate_sync(const Case& c, const std::string& shape, int rounds) {
    const std::size_t width = shape == "flat" ? 9 : 11;
    if (c.dag.tasks().size() != width * rounds) throw std::runtime_error("sync size");
    std::vector<std::vector<TaskId>> parents(width * rounds);
    for (const auto& t : c.dag.tasks()) {
        for (const auto& e : c.dag.adjacency()[t.id]) parents[e.to].push_back(t.id);
    }
    for (TaskId i = 0; i < parents.size(); ++i) {
        const auto slot = i % width, begin = i - slot;
        std::vector<TaskId> expected;
        if (slot < 8) {
            if (begin) expected.push_back(begin - 1);
        } else if (slot == 10) {
            expected = {begin + 8, begin + 9};
        } else {
            for (TaskId j = 0; j < (width == 9 ? 8u : 4u); ++j) {
                expected.push_back(begin + 4 * (slot - 8) + j);
            }
        }
        if (parents[i] != expected) throw std::runtime_error("incomplete sync round");
    }
}

// Separate mechanism probes. Never pool them with the two primary workloads.
inline Case probe(unsigned seed, int fast, bool heavy, bool tail) {
    Case c;
    std::mt19937 rng(seed);
    c.net.add_node("source");
    c.net.add_node("destination");
    c.net.add_link(0, 1, 1, 0);
    c.net.add_link(1, 0, 1, 0);
    c.ps.add_processor(1, 16, 0);
    for (int k = 0; k < fast; ++k) c.ps.add_processor(4, 8, 1);
    auto a = c.dag.add_task(4 + rng() % 11, 16);
    const int length = 2 + rng() % 4;
    for (int i = 1; i < length; ++i) {
        const auto next = c.dag.add_task(4 + rng() % 11, 16);
        c.dag.add_dependency(a, next, 0);
        a = next;
    }
    const auto b = c.dag.add_task(5 + rng() % 12, 16);
    c.dag.add_dependency(a, b, 0);
    const auto u = c.dag.add_task(40 + rng() % 80, 4);
    const auto v = c.dag.add_task(40 + rng() % 80, 4);
    const auto j = c.dag.add_task(60 + rng() % 101, 4);
    const auto x = c.dag.add_task((heavy ? 65 : 40) + rng() % (heavy ? 40 : 25), 4);
    c.dag.add_dependency(u, j, 8);
    c.dag.add_dependency(v, j, 8);
    c.dag.add_dependency(b, j, 4 + rng() % 9);
    c.dag.add_dependency(a, x, 15 + rng() % 22);
    if (tail) c.dag.add_task(10 + rng() % 25, 16);
    c.name = std::string("C_p") + std::to_string(fast + 1) + (heavy ? "_heavy" : "_light")
           + (tail ? "_tail_" : "_bare_") + std::to_string(seed);
    return c;
}

template<class Visit>
void for_seed(unsigned seed, Visit visit) {
    for (int p : {4, 12}) {
        for (bool rack : {false, true}) {
            const std::string net = rack ? "rack" : "direct";
            auto emit = [&](const Case& raw, const std::string& shape, int rounds) {
                const double ratio = measured_ccr(raw);
                for (const int tenth : {1, 10, 50, 100}) {
                    if (rounds && tenth < 50) continue;
                    const double target = tenth / 10.0;
                    auto c = scale(raw, target / ratio);
                    const std::string family = rounds ? "B" : "A";
                    c.name = family + "_" + shape + std::to_string(rounds) + "_" + net
                           + "_p" + std::to_string(p) + "_d" + std::to_string(tenth)
                           + "_" + std::to_string(seed);
                    visit(Input{std::move(c), family, shape, net, seed, rounds, target});
                }
            };
            for (const std::string shape : {"chain", "fork", "layered"}) {
                auto raw = cluster(p, rack);
                general(raw, shape, seed);
                emit(raw, shape, 0);
            }
            for (bool tree : {false, true}) {
                for (int rounds : {2, 5}) {
                    auto raw = cluster(p, rack);
                    sync_graph(raw, tree, rounds, seed);
                    emit(raw, tree ? "tree" : "flat", rounds);
                }
            }
        }
    }
    for (int fast : {2, 3}) {
        for (bool heavy : {false, true}) {
            for (bool tail : {false, true}) {
                visit(Input{probe(seed, fast, heavy, tail), "C",
                    std::string(heavy ? "heavy" : "light") + (tail ? "_tail" : "_bare"),
                    "shared", seed, 0, 0});
            }
        }
    }
}

}  // namespace step6
