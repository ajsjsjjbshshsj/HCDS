#pragma once

#include "problem.hpp"

#include <cstdint>
#include <functional>
#include <queue>
#include <set>
#include <tuple>
#include <utility>
#include <vector>

namespace hw40 {

class Balanced {
public:
    explicit Balanced(const Problem& p, bool protect_capacity = true);
    std::vector<Launch> step(int t);
    int next_change(int t) const;
    bool done() const { return p_.all_arrived() && sent_ == p_.kernel_count; }

private:
    using Node = std::pair<int, int>;  // request, kernel
    struct Card {
        int free = 0;
        int running = 0;
        int width = 0;  // sum of live requests' upper bounds on parallelism
        std::queue<Node> ready;
        // Sum of unstarted durations plus inclusive ends of running kernels.
        std::int64_t work = 0;
        std::int64_t left(int t) const { return work - std::int64_t(t) * running; }
    };

    int choose(int size, int width, int t) const;
    void admit(int t);
    void complete(int t);

    const Problem& p_;
    bool protect_;
    std::vector<Card> cards_;
    std::vector<int> home_;
    std::vector<int> width_, unfinished_;
    std::vector<std::vector<int>> indegree_;
    std::set<std::pair<int, int>> pending_;  // total tensor size, request
    using End = std::tuple<int, int, int>;  // last step, request, kernel
    std::priority_queue<End, std::vector<End>, std::greater<End>> ends_;
    std::vector<Node> unlocked_;
    int next_id_ = 1;
    int sent_ = 0;
};

}  // namespace hw40
