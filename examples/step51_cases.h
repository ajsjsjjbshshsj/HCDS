#pragma once

#include "step45_cases.h"

namespace step51 {

// 与 Step 4.5 共享原始开发输入。另列六个边界，均不进入正式留出集。
enum class Boundary { Simultaneous, Infeasible, ThirdRequest, Busy, Collision, Suffix };

inline step45::Case boundary(Boundary kind) {
    using B = Boundary;
    if (kind == B::Suffix || kind == B::ThirdRequest) {
        auto c = step45::competition(true, 3, 24);
        if (kind == B::Suffix) {
            c.name = "suffix";
            c.dag.add_task(4, 100);  // 排在 X 后，只有 P0 能运行
        } else {
            c.name = "third_request";
            c.dag.add_dependency(0, 3, 1);
        }
        c.fixed = {};
        return c;
    }
    step45::Case c;
    const bool blocked = kind == B::Busy;
    const bool infeasible = kind == B::Infeasible;
    c.name = blocked ? "busy" : infeasible ? "infeasible"
                   : kind == B::Collision ? "collision" : "same_time";
    c.ps.add_processor(1, 100, 0);
    c.ps.add_processor(3, 50, 1);
    c.ps.add_processor(infeasible ? 0.5 : 3, infeasible ? 200 : 20, 1);
    c.net.add_node("send");
    c.net.add_node("receive");
    c.net.add_link(0, 1, 1, 0);
    c.net.add_link(1, 0, 1, 0);
    c.dag.add_task(1, 100);
    c.dag.add_task(kind == B::Simultaneous ? 0 : 1, 100);
    c.dag.add_task(blocked ? 18 : 6, 10);
    c.dag.add_task(blocked ? 12 : 21, 40);
    c.dag.add_task(infeasible ? 1 : 9, infeasible ? 200 : 10);
    c.dag.add_dependency(0, 1, 0);
    c.dag.add_dependency(0, 4, 3);
    c.dag.add_dependency(1, 3, 1);
    if (blocked) {
        c.dag.add_dependency(0, 3, 0);  // C 占槽，J 无须等 C 交付
    } else {
        c.dag.add_dependency(2, 3, 2);
    }
    if (kind == B::Collision) c.dag.add_task(15, 40);
    return c;
}

template<class Visit>
void for_each_case(Visit visit) {
    for (int d = 1; d <= 4; ++d) visit(step45::competition(false, d, 12));
    for (bool shared : {true, false}) {
        for (int t = 2; t <= 12; ++t) {
            for (int b = 1; b <= 5; ++b) visit(step45::last_hop(shared, t, b));
        }
    }
    for (int w = 12; w <= 27; w += 3) visit(step45::competition(true, 3, w));
    for (int y : {1, 30}) visit(step45::competition(true, 3, 24, y));
    visit(step45::busy_slot());
    for (auto kind : {Boundary::Simultaneous, Boundary::Infeasible, Boundary::ThirdRequest,
                      Boundary::Busy, Boundary::Collision, Boundary::Suffix}) {
        visit(boundary(kind));
    }
}

}  // namespace step51
