#pragma once

#include "problem.hpp"

#include <cstdint>
#include <iosfwd>
#include <stdexcept>
#include <vector>

namespace hw40 {

struct InvalidAnswer : std::runtime_error {
    using std::runtime_error::runtime_error;
};

struct Metrics {
    std::int64_t latency = 0;
    int last = 0;
    int first_wait = 0;
    std::vector<int> peak_memory;
    std::vector<int> peak_concurrency;
    std::int64_t cost() const { return latency + last + first_wait; }
};

double score(std::int64_t cost, std::int64_t reference);

// Record irrevocable decisions online, then check actual execution in time order.
// A future consumer can be submitted before its producer's decision.
class Schedule {
public:
    explicit Schedule(const Problem& p);
    void submit(int round, const Launch& launch);
    bool done() const { return submitted_ == p_.kernel_count; }
    Metrics evaluate() const;

private:
    const Problem& p_;
    int submitted_ = 0;
    std::vector<std::vector<Launch>> plan_;
};

std::vector<Launch> read_reply(std::istream& in, int t, int max_count);
void check_end(std::istream& in);

}  // namespace hw40
