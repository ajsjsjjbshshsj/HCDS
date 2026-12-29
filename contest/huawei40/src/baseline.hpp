#pragma once

#include "problem.hpp"

#include <functional>
#include <queue>
#include <set>
#include <tuple>
#include <utility>
#include <vector>

namespace hw40 {

enum class Mode { Literal, Safe };

class Baseline {
public:
    Baseline(const Problem& problem, Mode mode);
    std::vector<Launch> step(int t);
    int next_change(int t) const;
    bool done() const { return p_.all_arrived() && sent_ == p_.kernel_count; }

private:
    struct GPU {
        int reserved = 0;
        int running = 0;
        std::queue<std::pair<int, int>> ready;
    };

    void admit();
    void complete(int t);

    const Problem& p_;
    Mode mode_;
    int next_id_ = 1;
    int sent_ = 0;
    bool retry_ = false;
    std::vector<GPU> gpus_;
    std::vector<int> home_;
    std::vector<std::vector<int>> remaining_;
    std::set<std::pair<int, int>> waiting_;  // (tensor sum, request)
    using Event = std::tuple<int, int, int>;  // (inclusive end, request, kernel)
    std::priority_queue<Event, std::vector<Event>, std::greater<Event>> ends_;
    std::vector<std::pair<int, int>> unlocked_;
};

}  // namespace hw40
