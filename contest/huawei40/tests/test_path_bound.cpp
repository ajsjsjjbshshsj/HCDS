#include "path_bound.hpp"

#include <iostream>
#include <numeric>
#include <random>
#include <stdexcept>
#include <vector>

namespace {
using namespace hw40;

void require(bool condition, const char* why) {
    if (!condition) throw std::runtime_error(why);
}

Request graph(int n) {
    Request r;
    r.kernels.resize(n + 1);
    for (auto& k : r.kernels) k.duration = 1;
    return r;
}

void add(Request& r, int u, int v, int size) {
    r.kernels[u].outputs.push_back({v, size});
    ++r.kernels[v].indegree;
    r.kernels[v].input_size += size;
    r.tensor_sum += size;
}

// Enumerate all predecessor-consistent cuts, including the instant after
// allocations and before same-step completions. No path decomposition is
// used by this oracle: the whole tensor must be present from the producer's
// start through the consumer's final running step.
void check_cuts(const Request& r) {
    const PathBound bound = path_bound(r);
    const int n = static_cast<int>(r.kernels.size());
    require(bound.release.size() == r.kernels.size(), "wrong kernel count");
    require(bound.reserve <= r.tensor_sum, "larger than full reservation");
    require(std::accumulate(bound.release.begin(), bound.release.end(), 0)
                == bound.reserve, "reservation leaked");
    int cuts = 1;
    for (int v = 1; v < n; ++v) {
        require(bound.release[v] >= 0 && bound.release[v] <= r.kernels[v].input_size,
                "impossible release");
        cuts *= 3;
    }
    enum { waiting, running, done };
    std::vector<int> state(n);
    for (int cut = 0; cut < cuts; ++cut) {
        int code = cut;
        int held = bound.reserve;
        for (int v = 1; v < n; ++v) {
            state[v] = code % 3;
            code /= 3;
            if (state[v] == done) held -= bound.release[v];
        }
        bool valid = true;
        int live = 0;
        for (int u = 1; u < n && valid; ++u) {
            for (const Tensor& edge : r.kernels[u].outputs) {
                if (state[edge.to] != waiting && state[u] != done) {
                    valid = false;
                    break;
                }
                if (state[u] != waiting && state[edge.to] != done) live += edge.size;
            }
        }
        require(!valid || live <= held, "allocation peak exceeds remaining reservation");
    }
}

void examples() {
    check_cuts(graph(1));
    Request chain = graph(7);
    for (int u = 1; u <= 6; ++u) add(chain, u, u + 1, 1);
    const auto a = path_bound(chain);
    require(a.reserve == 2 && a.release[6] == 1 && a.release[7] == 1,
            "only the final two consumers return space");
    check_cuts(chain);

    Request fork = graph(4);
    add(fork, 1, 2, 3);
    add(fork, 1, 3, 0);
    add(fork, 1, 4, 7);
    require(path_bound(fork).reserve == 10, "fan-out allocated at once");
    check_cuts(fork);

    Request join = graph(6);
    add(join, 1, 2, 1);
    add(join, 1, 3, 4);
    add(join, 2, 4, 8);
    add(join, 3, 4, 1);
    add(join, 4, 6, 6);
    add(join, 4, 5, 2);
    // Input order at the join is 2,3 and output order is 6,5.
    // Both paths attain their maximum on different pairs of edges.
    const auto b = path_bound(join);
    require(b.reserve == 19 && b.release == std::vector<int>({0, 0, 0, 2, 9, 2, 6}),
            "unstable adjacency pairing or wrong suffix difference");
    check_cuts(join);
}
}  // namespace

int main() {
    int seed = -1;
    try {
        examples();
        for (seed = 0; seed < 200; ++seed) {
            std::mt19937 rng(seed);
            const int n = 2 + seed % 7;
            Request r = graph(n);
            for (int v = 2; v <= n; ++v) {
                const int parent = 1 + static_cast<int>(rng() % (v - 1));
                for (int u = 1; u < v; ++u) {
                    if (u == parent || rng() % 3 == 0) {
                        add(r, u, v, static_cast<int>(rng() % 11));
                    }
                }
            }
            check_cuts(r);
        }
    } catch (const std::exception& e) {
        std::cerr << "seed=" << seed << ' ' << e.what() << '\n';
        return 1;
    }
    return 0;
}
