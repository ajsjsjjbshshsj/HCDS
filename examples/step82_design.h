#pragma once

#include "hcds/sp_tca_heft_scheduler.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <random>
#include <string>
#include <vector>

namespace step82 {

using Level = hcds::PruningLevel;
inline constexpr std::array<Level, 5> levels{
    Level::Disabled, Level::Ordered, Level::NoQueue, Level::Capacity, Level::SlotDeadline};
inline constexpr std::array<const char*, 5> names{"full", "ordered", "lower", "capacity", "slot"};
inline constexpr unsigned seed = 8206100;

struct Variant {
    std::size_t method;
    bool detail, cache;

    const char* output() const { return detail ? "detail" : "light"; }
    const char* routing() const { return cache ? "cache" : "cold"; }
    std::string label() const {
        return std::string(names.at(method)) + "." + output() + "." + routing();
    }
};

struct Pair {
    Variant a, b;
};

// 每对只改变一个因素。A/B 指固定的比较方向，与谁先执行无关。
inline std::vector<Pair> comparisons() {
    std::vector<Pair> pairs;
    for (std::size_t a = 0; a < names.size(); ++a) {
        for (bool cache : {false, true}) {
            pairs.push_back({{a, true, cache}, {a, false, cache}});
            for (bool detail : {false, true}) {
                for (std::size_t b = a + 1; b < names.size(); ++b) {
                    pairs.push_back({{a, detail, cache}, {b, detail, cache}});
                }
            }
        }
        for (bool detail : {false, true}) {
            pairs.push_back({{a, detail, false}, {a, detail, true}});
        }
    }
    return pairs;
}

// 固定 Fisher-Yates 的取样映射，使两套标准库可复现相同的执行顺序。
template<class Sequence>
void permute(Sequence& items, std::mt19937& rng) {
    constexpr auto range = std::uint64_t{1} << 32;
    for (auto n = items.size(); n > 1; --n) {
        const auto limit = range - range % n;
        auto x = rng();
        while (x >= limit) x = rng();
        std::swap(items[n - 1], items[x % n]);
    }
}

inline std::array<bool, 10> balanced_orders(std::mt19937& rng) {
    std::array<bool, 10> ab{};
    std::fill_n(ab.begin(), ab.size() / 2, true);
    permute(ab, rng);
    return ab;
}

}  // namespace step82
