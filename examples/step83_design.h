#pragma once

#include "step82_design.h"

namespace step83 {
inline constexpr unsigned seed = 8306100;
inline constexpr std::array<const char*, 9> names{
    "full", "ordered", "lower", "capacity", "slot", "basis", "pre", "stop", "both"};

inline std::vector<step82::Pair> comparisons() {
    constexpr std::pair<std::size_t, std::size_t> contrasts[]{
        {0, 3}, {0, 8}, {1, 8}, {2, 8}, {3, 5}, {3, 8}, {4, 8},
        {5, 6}, {5, 7}, {6, 8}, {7, 8}, {0, 5}, {0, 6}, {0, 7}};
    std::vector<step82::Pair> pairs;
    for (bool detail : {false, true}) {
        for (bool cache : {false, true}) {
            for (const auto& [a, b] : contrasts)
                pairs.push_back({{a, detail, cache}, {b, detail, cache}});
        }
        for (const auto m : {0u, 3u, 5u, 6u, 7u, 8u})
            pairs.push_back({{m, detail, false}, {m, detail, true}});
    }
    return pairs;
}

inline std::string label(step82::Variant v) {
    return std::string(names.at(v.method)) + "." + v.output() + "." + v.routing();
}
}  // namespace step83
