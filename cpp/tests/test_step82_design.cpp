#include "step82_design.h"
#include "test_support.h"

#include <set>

int main() {
    using namespace step82;
    std::set<std::pair<std::string, std::string>> compared;
    std::set<std::string> variants;
    auto pairs = comparisons();
    std::mt19937 first(seed + 1), repeat(seed + 1), other(seed + 2);
    auto again = pairs;
    permute(pairs, first);
    permute(again, repeat);
    bool distinct = false;
    for (std::size_t i = 0; i < pairs.size(); ++i) {
        const auto [a, b] = pairs[i];
        test::check(a.label() == again[i].a.label() && b.label() == again[i].b.label(),
                    "non-deterministic pair order");
        test::check((a.method != b.method) + (a.detail != b.detail) + (a.cache != b.cache) == 1,
                    "pair confounds factors");
        test::check(a.method <= b.method && a.detail >= b.detail && a.cache <= b.cache, "contrast direction");
        compared.emplace(a.label(), b.label());
        variants.insert(a.label());
        variants.insert(b.label());
        const auto order = balanced_orders(first);
        test::check(order == balanced_orders(repeat), "non-deterministic AB/BA");
        test::check(std::count(order.begin(), order.end(), true) == 5, "unbalanced AB/BA");
        if (order != balanced_orders(other)) distinct = true;
    }
    test::check(distinct && variants.size() == 20 && pairs.size() == 60 &&
                compared.size() == pairs.size(), "missing comparisons or independent streams");
}
