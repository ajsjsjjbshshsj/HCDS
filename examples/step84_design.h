#pragma once

#include "step82_design.h"

namespace step84 {
using step82::Level;

inline constexpr unsigned seed = 8406100;
inline constexpr std::array<const char*, 11> names{
    "full", "ordered", "lower", "capacity", "slot", "tight", "suffix", "limited", "fast", "prop", "propfast"};
inline constexpr std::array<Level, names.size()> levels{
    Level::Disabled, Level::Ordered, Level::NoQueue, Level::Capacity, Level::SlotDeadline,
    Level::Tight, Level::Suffix, Level::Limited, Level::Fast, Level::Propagate, Level::PropagateFast};

inline std::vector<step82::Pair> comparisons() {
    // 每个新方法都与原 Full 直接配对。分项消融只变一项，不在同一对中交换缓存。
    constexpr std::pair<std::size_t, std::size_t> contrasts[]{
        {0, 3}, {0, 5}, {0, 6}, {0, 7}, {0, 8}, {0, 9}, {0, 10},
        {1, 8}, {2, 8}, {3, 8}, {4, 8}, {3, 5}, {4, 5}, {5, 6}, {6, 7},
        {7, 8}, {5, 8}, {5, 9}, {9, 10}, {8, 10}};
    std::vector<step82::Pair> pairs;
    for (bool detail : {false, true}) {
        for (bool cache : {false, true}) {
            for (const auto& [a, b] : contrasts)
                pairs.push_back({{a, detail, cache}, {b, detail, cache}});
        }
    }
    return pairs;
}
}  // namespace step84
