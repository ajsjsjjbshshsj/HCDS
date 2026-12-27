#pragma once

#include "balanced.hpp"

#include <cstdint>
#include <ctime>
#include <functional>
#include <vector>

namespace hw40 {

enum class P2Mode { Search, Rebuild, Priority, Paths, Single, Baseline };

// CPU time since process startup includes the interaction before the last batch.
// The injected clock also makes deadline tests independent of machine speed.
struct SearchBudget {
    using Clock = std::function<std::clock_t()>;
    Clock now;
    int limit_ms;
    explicit SearchBudget(int ms = 350, Clock clock = std::clock) : now(clock), limit_ms(ms) {}
    bool available() const {
        const auto at = now();
        return at >= 0 && double(at) * 1000 < double(limit_ms) * CLOCKS_PER_SEC;
    }
};

struct P2Options {
    P2Mode mode;
    SearchBudget budget;
    explicit P2Options(P2Mode m = P2Mode::Search, SearchBudget b = SearchBudget())
        : mode(m), budget(b) {}
};

struct SearchStats {
    int attempted = 0;
    int completed = 0;
    bool cutoff = false;
    bool at_bound = false;
    std::int64_t baseline = 0;
    std::int64_t chosen = 0;
};

class P2 {
public:
    explicit P2(const Problem& p, P2Options options = P2Options());
    std::vector<Launch> step(int t);
    int next_change(int t) const { return original_.next_change(t); }
    bool done() const { return original_.done(); }
    const SearchStats& stats() const { return stats_; }

private:
    const Problem& p_;
    P2Options options_;
    Balanced original_;
    std::vector<Launch> committed_;
    SearchStats stats_;
};
}  // namespace hw40
