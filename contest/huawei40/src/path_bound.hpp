#pragma once

#include "problem.hpp"

#include <algorithm>
#include <vector>

namespace hw40 {

struct PathBound {
    int reserve;
    // Return this amount at completion of the consumer, not at its start.
    std::vector<int> release;
};

// Precondition: one GPU for the whole request, numbered topologically as
// checked by read_round. Split the edges into disjoint paths by pairing the
// i-th incoming edge (source, adjacency order) with the i-th outgoing edge.
// Non-adjacent tensors on one path cannot coexist: the earlier consumer must
// finish before the later producer starts. Adjacent tensors CAN coexist.
inline PathBound path_bound(const Request& r) {
    const int n = static_cast<int>(r.kernels.size());
    PathBound result{0, std::vector<int>(n)};
    std::vector<int> offset(n + 1), remaining(n);
    for (int u = 1; u < n; ++u) {
        offset[u + 1] = offset[u] + static_cast<int>(r.kernels[u].outputs.size());
        remaining[u] = r.kernels[u].indegree;
    }

    // Reverse traversal recovers the incoming edge index by counting down.
    // A flat suffix table avoids allocating a container per path.
    std::vector<int> peak(offset[n]);
    for (int u = n - 1; u >= 1; --u) {
        const auto& edges = r.kernels[u].outputs;
        for (int i = static_cast<int>(edges.size()) - 1; i >= 0; --i) {
            const int v = edges[i].to;
            const int j = --remaining[v];
            const auto& next = r.kernels[v].outputs;
            const bool paired = j < static_cast<int>(next.size());
            const int tail = paired ? peak[offset[v] + j] : 0;
            const int overlap = edges[i].size + (paired ? next[j].size : 0);
            const int here = std::max(tail, overlap);
            peak[offset[u] + i] = here;

            // The decreases telescope to the initial peak of each path.
            // Do not release the input size again when the kernel completes.
            result.release[v] += here - tail;
            result.reserve += here - tail;
        }
    }
    return result;
}

}  // namespace hw40
