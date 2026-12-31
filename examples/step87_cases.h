#pragma once
#include "step86_cases.h"

namespace step87 {
using step86::Input;

struct Group {
    unsigned seed;
    int tasks, degree;
    bool spread;
};

// 先确定独立基础图。每个种子只构造一个带权 DAG，随后才派生网络变体。
inline std::vector<Group> groups() {
    std::vector<Group> rows;
    for (int i = 0; i < 40; ++i)
        rows.push_back({870100u + i, 100, 4 << (i % 4), (i / 4) % 2 != 0});
    for (int i = 0; i < 12; ++i)
        rows.push_back({870200u + i, 50, 4 << (i % 4), (i / 4) % 2 != 0});
    for (int i = 0; i < 6; ++i)
        rows.push_back({870300u + i, 500, i % 2 ? 32 : 16, (i / 2) % 2 != 0});
    return rows;
}

inline std::vector<Input> cases(const std::filesystem::path& source) {
    std::vector<Input> result;
    for (const auto& g : groups()) {
        const auto graph = step86::inputs::joins(g.tasks,g.degree,g.spread,g.seed);
        for (const std::string net : {"direct", "last", "middle"}) {
            if (g.tasks != 100 && net == "last") continue;
            Input x;
            x.primary = g.tasks == 100;
            x.family = g.tasks == 50 ? "small" : "join";
            x.group = "s" + std::to_string(g.seed);
            x.seed = g.seed;
            x.arrival = g.spread ? "spread" : "burst";
            x.speed = "mixed";
            x.layout = "blocked";
            x.topology = net;
            x.c.name = x.group + "_" + net;
            x.c.dag = graph;
            step86::inputs::configure(x, 8);
            result.push_back(std::move(x));
        }
    }
    step86::inputs::add_public(result,source);
    if (result.size() != 184) throw std::runtime_error("wrong frozen matrix size");
    return result;
}
}  // namespace step87
