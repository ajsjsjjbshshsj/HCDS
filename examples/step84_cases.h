#pragma once

#include "step45_cases.h"

namespace step84 {

// B、C、A 依次占 P0..2 的 [0,1)。J 的内存仅 P3 和 P4 满足。
// P4 的首个无排队下界为 9，实际 B 和 A 在同一末跳上排到 10，故 U = 12。
// P3 通过 A 的端点接收 B、C，二者都在 7 s 到达。A 虽最后试排，却能插入 [1,2)。
// 对照只改变 C 在共享末跳的时长，连同此前到达时刻和先访问的 P4 工期均保持不变。
inline step45::Case local_overload(bool tie) {
    step45::Case c;
    c.name = tie ? "local_tie" : "local_overload";
    for (int p = 0; p < 5; ++p) {
        c.net.add_node("p" + std::to_string(p));
        c.ps.add_processor(p < 3 ? 100 : 10, p < 3 ? 1 : 2, p);
    }
    const auto sw = c.net.add_node("to_p4");
    const double bytes_c = tie ? 1 : 2;
    c.net.add_link(0, 2, 2, 5);
    c.net.add_link(1, 2, bytes_c, 5);
    c.net.add_link(2, 3, 1, 0);
    c.net.add_link(0, sw, 1, 0);
    c.net.add_link(2, sw, 1, 1);
    c.net.add_link(sw, 4, 1, 2);
    c.net.add_link(1, 4, bytes_c, 1);
    for (int i = 0; i < 3; ++i) c.dag.add_task(100, 1);
    c.join = c.dag.add_task(20, 2);
    c.dag.add_dependency(0, c.join, 2);
    c.dag.add_dependency(1, c.join, bytes_c);
    c.dag.add_dependency(2, c.join, 1);
    return c;
}

}  // namespace step84
