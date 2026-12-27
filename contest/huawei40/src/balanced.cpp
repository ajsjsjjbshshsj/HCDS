#include "balanced.hpp"

#include <algorithm>
#include <limits>

namespace hw40 {

Balanced::Balanced(const Problem& p, bool protect_capacity)
    : p_(p), protect_(protect_capacity), cards_(p.capacity.size()),
      home_(p.count + 1), width_(p.count + 1, 1), unfinished_(p.count + 1),
      indegree_(p.count + 1) {
    for (int g = 1; g < int(cards_.size()); ++g) cards_[g].free = p.capacity[g];
}

int Balanced::choose(int size, int width, int t) const {
    int largest = -1, second = -1;
    for (int g = 1; g < int(cards_.size()); ++g) {
        const int space = cards_[g].free;
        if (space > largest) {
            second = largest;
            largest = space;
        } else {
            second = std::max(second, space);
        }
    }
    if (largest < size) return 0;

    // Only a unique largest card can be the last feasible home. Ignore
    // requests too large to fit anywhere in this round.
    int keep = 0;
    if (protect_ && largest > second && pending_.size() > 1) {
        auto it = pending_.upper_bound({largest, p_.count});
        const int demand = (--it)->first;  // the smallest pending request fits
        if (demand > size && demand > second) keep = demand;
    }

    int best = 0;
    std::tuple<bool, bool, int, std::int64_t, int> best_key;
    for (int g = 1; g < int(cards_.size()); ++g) {
        const auto& card = cards_[g];
        if (card.free < size) continue;
        const bool blocks = card.free == largest && card.free - size < keep;
        const bool queues = card.running + int(card.ready.size()) >= p_.concurrency;
        // If unknown arrivals remain, keep larger cards free when the smaller
        // card can run all admitted graphs without any slot contention.
        const bool fits = card.width + width <= p_.concurrency;
        const int capacity = protect_ && next_id_ <= p_.count && fits
                                 ? p_.capacity[g] : p_.capacity[1];
        const auto key = std::make_tuple(blocks, queues, capacity, card.left(t), -g);
        if (!best || key < best_key) {
            best = g;
            best_key = key;
        }
    }
    return best;
}

void Balanced::admit(int t) {
    while (!pending_.empty()) {
        const int size = pending_.begin()->first;
        const int id = pending_.begin()->second;
        const int g = choose(size, width_[id], t);
        if (!g) break;  // all larger requests also fail the capacity check
        pending_.erase(pending_.begin());
        Card& card = cards_[g];
        card.free -= size;
        card.width += width_[id];
        home_[id] = g;
        const auto& kernels = p_.requests[id].kernels;
        unfinished_[id] = int(kernels.size()) - 1;
        indegree_[id].reserve(kernels.size());
        for (const auto& kernel : kernels) {
            indegree_[id].push_back(kernel.indegree);
            card.work += kernel.duration;
        }
        card.ready.emplace(id, 1);
    }
}

void Balanced::complete(int t) {
    // Release everything already finished if the peer advances its clock.
    // No new launches can be backdated to a tick that we did not receive.
    while (!ends_.empty() && std::get<0>(ends_.top()) <= t) {
        int end, id, v;
        std::tie(end, id, v) = ends_.top();
        ends_.pop();
        auto& card = cards_[home_[id]];
        --card.running;
        card.work -= end;
        if (--unfinished_[id] == 0) card.width -= width_[id];
        const auto& kernel = p_.requests[id].kernels[v];
        card.free += kernel.input_size;
        for (const auto& edge : kernel.outputs) {
            if (--indegree_[id][edge.to] == 0) unlocked_.emplace_back(id, edge.to);
        }
    }
}

std::vector<Launch> Balanced::step(int t) {
    while (next_id_ < int(p_.requests.size()) && p_.requests[next_id_].arrival == t) {
        const auto& request = p_.requests[next_id_];
        // One root initially. Finishing a node removes it and can unlock at
        // most its outdegree successors. Ignore all decreases for a safe bound.
        for (const auto& node : request.kernels) {
            width_[next_id_] += std::max(0, int(node.outputs.size()) - 1);
        }
        pending_.emplace(request.tensor_sum, next_id_);
        ++next_id_;
    }
    complete(t);
    admit(t);
    // Preserve P0 FIFO order: old waiters, new roots, then simultaneous unlocks.
    std::sort(unlocked_.begin(), unlocked_.end());
    for (const auto& node : unlocked_) cards_[home_[node.first]].ready.push(node);
    unlocked_.clear();

    std::vector<Launch> launches;
    for (int g = 1; g < int(cards_.size()); ++g) {
        Card& card = cards_[g];
        while (card.running < p_.concurrency && !card.ready.empty()) {
            int id, v;
            std::tie(id, v) = card.ready.front();
            card.ready.pop();
            ++card.running;
            // Replace this kernel's duration in work by its last step t + duration.
            card.work += t;
            ends_.emplace(t + p_.requests[id].kernels[v].duration, id, v);
            launches.push_back({id, v, t + 1, g});
        }
    }
    sent_ += int(launches.size());
    return launches;
}

int Balanced::next_change(int) const {
    return ends_.empty() ? std::numeric_limits<int>::max() : std::get<0>(ends_.top());
}

}  // namespace hw40
