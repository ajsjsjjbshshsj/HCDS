#pragma once

#include "step82_design.h"

namespace step85 {
using step82::Level;

inline constexpr unsigned seed = 8506100;
inline constexpr std::array<const char*, 16> names{
    "full", "ordered", "lower", "capacity", "slot", "tight", "fast", "single", "multi",
    "pressure", "predict", "always", "never", "reverse", "random", "shadow"};
inline constexpr std::array<Level, names.size()> levels{
    Level::Disabled, Level::Ordered, Level::NoQueue, Level::Capacity, Level::SlotDeadline,
    Level::Tight, Level::Fast, Level::Single, Level::Multi, Level::Pressure, Level::Predict,
    Level::Always, Level::Never, Level::Reverse, Level::Random, Level::Shadow};

inline std::vector<step82::Pair> comparisons() {
    // 固定/自适应 × 单窗/多窗的四条边都直接配对，另测强对照、简单触发和误判。
    constexpr std::pair<std::size_t, std::size_t> contrasts[]{
        {0, 3}, {0, 7}, {0, 8}, {0, 9}, {0, 10}, {0, 11}, {0, 12}, {0, 13}, {0, 14}, {0, 15},
        {2, 8}, {3, 8}, {3, 7}, {5, 7}, {6, 8}, {5, 6}, {7, 8},
        {9, 8}, {10, 8}, {2, 12}, {6, 11}, {1, 15}, {1, 8}, {4, 8}, {13, 8}, {14, 8}};
    std::vector<step82::Pair> pairs;
    for (bool detail : {false, true}) {
        for (bool cache : {false, true}) {
            for (const auto& [a, b] : contrasts)
                pairs.push_back({{a, detail, cache}, {b, detail, cache}});
        }
    }
    return pairs;
}
}  // namespace step85
