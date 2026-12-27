#pragma once

#include "p3.hpp"

#include <ctime>
#include <utility>

namespace hw40 {

// The reader accepts a wider range than P3's priority arithmetic. Keep the
// wire schedule if the first batch needs it. Once P3 has sent decisions its
// own complete continuation is the only fallback compatible with that prefix.
class P4 {
public:
    explicit P4(const Problem& p, SearchBudget budget = SearchBudget(500))
        : p_(p), clock_(std::move(budget.now)), wire_(p),
          online_(p, P3Options(P3Mode::Online, SearchBudget(budget.limit_ms, [this]() {
              return eligible_ ? clock_() : std::clock_t(-1);
          }))) {
        eligible_ = p.count <= 2000 && p.capacity.size() <= 65 && p.concurrency <= 128
                    && p.capacity[1] <= 2000000;
        for (std::size_t g = 2; g < p.capacity.size(); ++g) {
            if (p.capacity[g] > p.capacity[g - 1]) eligible_ = false;
        }
    }

    P4(const P4&) = delete;
    P4& operator=(const P4&) = delete;

    std::vector<Launch> step(int t) {
        // Check each new graph only once. A serial reservation has zero-size
        // scheduling edges but a nonzero peak held until the last completion.
        // Never interpret those edges as physical tensors in a search.
        if (eligible_ && seen_ < p_.requests.size()) {
            eligible_ = p_.kernel_count <= 32000 && p_.deadline() <= 4000000;
            while (eligible_ && seen_ < p_.requests.size()) {
                const auto& request = p_.requests[seen_++];
                int total = 0;
                for (const auto& node : request.kernels) {
                    for (const auto& edge : node.outputs) total += edge.size;
                }
                if (total != request.tensor_sum) eligible_ = false;
            }
        }
        if (!started_ && !eligible_) return wire_.step(t);
        started_ = true;
        return online_.step(t);
    }

    int next_change(int t) const {
        return started_ ? online_.next_change(t) : wire_.next_change(t);
    }

    bool done() const { return started_ ? online_.done() : wire_.done(); }

private:
    const Problem& p_;
    SearchBudget::Clock clock_;
    bool eligible_ = true;
    bool started_ = false;
    std::size_t seen_ = 1;
    Balanced wire_;
    P3 online_;
};

}  // namespace hw40
