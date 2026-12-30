#pragma once

#include "step51_cases.h"

#include <random>

namespace step52 {
using step45::Case;

enum class Probe { Capacity, Gap, Tie, MultiHop };

// Q 固定占 P0，三个生产者分别在 P1..3 的 [0,1) 运行。
// J 只可去 P4、P5。改变通路与一个既有计算区间，隔离各级的作用。
inline Case probe(Probe kind) {
    Case c;
    c.name = kind == Probe::Capacity ? "capacity" : kind == Probe::Gap ? "gap"
           : kind == Probe::Tie ? "late_tie" : "multihop";
    for (int p = 0; p < 6; ++p) {
        c.net.add_node("p" + std::to_string(p));
        c.ps.add_processor(p < 4 ? 100 : 10, p < 4 ? 1 : p == 4 ? 10 : 20, p);
    }
    c.dag.add_task(700, 1);
    for (int i = 1; i <= 3; ++i) c.dag.add_task(100, 1);
    c.join = c.dag.add_task(20, 10);
    for (int i = 1; i <= 3; ++i) c.dag.add_dependency(i, c.join, 1);
    if (kind == Probe::Gap) {
        c.dag.add_task(30, 20);
        c.dag.add_dependency(0, 5, 0);  // P5 上的 [7,10)
        const auto sw = c.net.add_node("left");
        for (int p = 1; p <= 3; ++p) c.net.add_link(p, sw, 1, 0);
        c.net.add_link(sw, 4, 1, 1);
    } else if (kind == Probe::MultiHop) {
        // P4 的无排队 EFT 为 6，实际为 7。P5 最后一跳恰好能装下三个输入。
        const auto sw = c.net.add_node("left");
        for (int p = 1; p <= 3; ++p) c.net.add_link(p, sw, 2, 2);
        c.net.add_link(sw, 4, 2, 0);
    } else {
        for (int p = 1; p <= 3; ++p) c.net.add_link(p, 4, 1, kind == Probe::Tie ? 6 : 2);
    }
    const auto right = c.net.add_node("right");
    for (int p = 1; p <= 3; ++p) {
        c.net.add_link(p, right, 1, kind == Probe::MultiHop ? 0.75 : 0);
    }
    if (kind == Probe::MultiHop) {
        const auto last = c.net.add_node("last");
        c.net.add_link(right, last, 2, 0.25);
        c.net.add_link(last, 5, 2, 0);
    } else {
        c.net.add_link(right, 5, 1, 1);
    }
    return c;
}

// 固定种子，使用原始 mt19937 输出取模，避免跨标准库分布实现差异。
inline Case layered(unsigned seed, int processors, int fanin, bool shared, bool staggered) {
    Case c;
    c.name = std::string(shared ? "shared" : "direct") + "_p" + std::to_string(processors)
           + "_k" + std::to_string(fanin) + (staggered ? "_spread_" : "_sync_")
           + std::to_string(seed);
    std::mt19937 random(seed);
    for (int p = 0; p < processors; ++p) {
        c.net.add_node("p" + std::to_string(p));
        c.ps.add_processor(1 << (p % 3), 1 << (p % 4), p);
    }
    if (shared) {
        const auto root = c.net.add_node("root");
        const auto rack = c.net.add_node("rack0");
        c.net.add_node("rack1");
        for (int p = 0; p < processors; ++p) {
            c.net.add_link(p, rack + p % 2, 8, 0);
            c.net.add_link(rack + p % 2, p, 4, 0);
        }
        for (int i = 0; i < 2; ++i) {
            c.net.add_link(rack + i, root, 2, 0);
            c.net.add_link(root, rack + i, 2, 0);
        }
    } else {
        for (int p = 0; p < processors; ++p) {
            for (int q = 0; q < processors; ++q) {
                if (p != q) c.net.add_link(p, q, 2, 0);
            }
        }
    }
    c.bandwidth = 2;
    constexpr int width = 12;
    for (int layer = 0; layer < 8; ++layer) {
        for (int j = 0; j < width; ++j) {
            const auto work = 8 * (1 + random() % (staggered ? 16 : 1));
            const auto id = c.dag.add_task(work, 1u << (random() % 3));
            if (layer == 0) continue;
            int offset = static_cast<int>(random() % width);
            for (int k = 0; k < fanin; ++k) {
                const auto parent = (layer - 1) * width + (offset + k) % width;
                const auto bytes = 8 * (1 + random() % 8);
                c.dag.add_dependency(parent, id, bytes);
            }
        }
    }
    return c;
}

template<class Visit>
void generated(Visit visit) {
    for (int p : {4, 8, 16}) {
        for (int k : {2, 8}) {
            for (bool shared : {false, true}) {
                for (bool spread : {false, true}) {
                    for (unsigned seed = 5200; seed < 5204; ++seed) {
                        visit(layered(seed, p, k, shared, spread), seed);
                    }
                }
            }
        }
    }
}

}  // namespace step52
