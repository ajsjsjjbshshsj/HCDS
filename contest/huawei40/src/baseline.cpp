#include "baseline.hpp"

#include <algorithm>

namespace hw40 {

Baseline::Baseline(const Problem& problem, Mode mode)
    : p_(problem), mode_(mode), gpus_(problem.capacity.size()),
      home_(problem.count + 1), remaining_(problem.count + 1) {}

void Baseline::admit() {
    retry_ = false;
    while (!waiting_.empty()) {
        const int size = waiting_.begin()->first;
        const int id = waiting_.begin()->second;
        int g = int(gpus_.size()) - 1;
        while (g > 0 && p_.capacity[g] - gpus_[g].reserved < size) --g;
        // All remaining requests are at least this large. Nothing else can fit.
        if (g == 0) break;
        waiting_.erase(waiting_.begin());
        home_[id] = g;
        gpus_[g].reserved += size;
        for (const auto& node : p_.requests[id].kernels) {
            remaining_[id].push_back(node.indegree);
        }
        gpus_[g].ready.emplace(id, 1);
    }
}

void Baseline::complete(int t) {
    while (!ends_.empty() && std::get<0>(ends_.top()) == t) {
        const int id = std::get<1>(ends_.top());
        const int node = std::get<2>(ends_.top());
        ends_.pop();
        auto& gpu = gpus_[home_[id]];
        --gpu.running;
        const Kernel& kernel = p_.requests[id].kernels[node];
        gpu.reserved -= kernel.input_size;
        if (kernel.input_size > 0 && !waiting_.empty()) retry_ = true;
        for (const Tensor& edge : kernel.outputs) {
            if (--remaining_[id][edge.to] == 0) unlocked_.emplace_back(id, edge.to);
        }
    }
}

std::vector<Launch> Baseline::step(int t) {
    while (next_id_ < int(p_.requests.size()) && p_.requests[next_id_].arrival == t) {
        waiting_.emplace(p_.requests[next_id_].tensor_sum, next_id_);
        ++next_id_;
        retry_ = true;
    }
    // Empty rounds still need a protocol reply, but no queue or GPU scan.
    if (!retry_ && (ends_.empty() || std::get<0>(ends_.top()) != t)) return {};

    // Only the reservation order changes. Both modes launch at t + 1.
    if (mode_ == Mode::Literal) admit();
    complete(t);
    if (mode_ == Mode::Safe) admit();

    std::sort(unlocked_.begin(), unlocked_.end());
    for (const auto& entry : unlocked_) gpus_[home_[entry.first]].ready.push(entry);
    unlocked_.clear();

    std::vector<Launch> launches;
    for (int g = 1; g < int(gpus_.size()); ++g) {
        auto& gpu = gpus_[g];
        while (gpu.running < p_.concurrency && !gpu.ready.empty()) {
            const int id = gpu.ready.front().first;
            const int node = gpu.ready.front().second;
            gpu.ready.pop();
            ++gpu.running;
            ++sent_;
            launches.push_back({id, node, t + 1, g});
            ends_.emplace(t + p_.requests[id].kernels[node].duration, id, node);
        }
    }
    return launches;
}

// Only the local reference runner and a solver that has seen all N requests
// can skip rounds. A deferred literal admission must be retried on t + 1.
int Baseline::next_change(int t) const {
    if (retry_) return t + 1;
    int next = p_.deadline();
    if (!ends_.empty()) next = std::min(next, std::get<0>(ends_.top()));
    if (next_id_ < int(p_.requests.size())) {
        next = std::min(next, p_.requests[next_id_].arrival);
    }
    return next;
}

}  // namespace hw40
