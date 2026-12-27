#pragma once

#include "p2.hpp"

namespace hw40 {

enum class P3Mode { Leaves, Split, Dynamic, Online };

struct P3Options {
    P3Mode mode;
    SearchBudget budget;
    explicit P3Options(P3Mode m = P3Mode::Online, SearchBudget b = SearchBudget(500))
        : mode(m), budget(b) {}
};

class P3 {
public:
    explicit P3(const Problem& p, P3Options options = P3Options());
    std::vector<Launch> step(int t);
    int next_change(int t) const;
    bool done() const { return finished_; }

private:
    const Problem& p_;
    P3Options options_;
    P2 original_;
    bool rolling_ = false;
    bool finished_ = false;
    int known_ = 0;
    std::vector<Launch> issued_;
    // Min-heap of complete, tentative decisions. Both starts and safe card
    // tails are relative to shift_, so a skipped input tick costs O(1).
    std::vector<Launch> pending_;
    std::vector<int> tails_;
    int shift_ = 0;

    void append(int t);
    void improve(int t, const SearchBudget& budget);
};

}  // namespace hw40
