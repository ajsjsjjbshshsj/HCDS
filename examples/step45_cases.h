#pragma once

#include "hcds/tca_heft_scheduler.h"

#include <string>

namespace step45 {

struct Case {
    std::string name;
    hcds::Dag dag;
    hcds::ProcessorSet ps;
    hcds::NetworkTopology net;
    double bandwidth = 1;
    hcds::SimulationPlan fixed;
    hcds::TaskId join = 3;

    hcds::StaticCommunicationCosts costs() const {
        std::vector<std::vector<double>> b(ps.size(), std::vector<double>(ps.size(), bandwidth));
        for (std::size_t i = 0; i < ps.size(); ++i) {
            b[i][i] = 0;
        }
        return hcds::StaticCommunicationCosts(b, std::vector<double>(ps.size(), 0));
    }
};

// A, B, C, J, X. 可选的独立出口 Y 只能在第四个槽运行。
inline Case competition(bool third, int d, int w, int extra = 0) {
    Case c;
    c.name = third ? "three_w" + std::to_string(w) : "two_d" + std::to_string(d);
    c.dag.add_task(1, 100);
    c.dag.add_task(1, 100);
    for (const int work : {6, w, 9}) {
        c.dag.add_task(work, 10);
    }
    c.dag.add_dependency(0, 1, 0);
    c.dag.add_dependency(0, 4, d);
    c.dag.add_dependency(1, 3, 1);
    c.dag.add_dependency(2, 3, 2);
    c.ps.add_processor(1, 100, 0);
    c.ps.add_processor(3, 50, 1);
    c.net.add_node("source");
    c.net.add_node("target");
    c.net.add_link(0, 1, 1, 0);
    c.net.add_link(1, 0, 1, 0);
    c.fixed = {{0, 0, 1, 1, 1}, {{0, 1}, {2, 3, 4}}};
    if (third) {
        c.ps.add_processor(3, 50, 1);
        c.fixed = {{0, 0, 1, 1, 2}, {{0, 1}, {2, 3}, {4}}};
    }
    if (extra) {
        c.name += "_y" + std::to_string(extra);
        c.dag.add_task(extra, 200);
        c.ps.add_processor(1, 200, 0);
        c.fixed.processor_for_task.push_back(3);
        c.fixed.execution_order.push_back({5});
    }
    return c;
}

inline Case last_hop(bool shared, int t, int b) {
    Case c;
    c.name = std::string(shared ? "shared" : "split") + "_t" + std::to_string(t)
             + "_b" + std::to_string(b);
    c.join = 2;
    for (int i = 0; i < 3; ++i) {
        const auto memory = i == 2 ? 100 : 10;
        c.dag.add_task(27720, memory);
        c.ps.add_processor(i == 2 ? 27720.0 / t : 27720.0, memory, i);
        c.net.add_node(std::to_string(i));
    }
    c.dag.add_dependency(0, 2, 60);
    c.dag.add_dependency(1, 2, 60);
    c.net.add_node("switch_A");
    if (!shared) {
        c.net.add_node("switch_B");
    }
    c.net.add_link(0, 3, 60, 0);
    c.net.add_link(1, shared ? 3 : 4, 60, 0);
    c.net.add_link(3, 2, 60.0 / b, 0);
    if (!shared) {
        c.net.add_link(4, 2, 60.0 / b, 0);
    }
    c.bandwidth = 60.0 / (1 + b);
    c.fixed = {{0, 1, 2}, {{0}, {1}, {2}}};
    return c;
}

// Step 4.4 的平行链路示例。固定槽序与按实际就绪时间派发分开重放。
inline Case busy_slot() {
    Case c;
    c.name = "slot_15_17_16";
    c.join = 4;
    for (const auto work : {8, 8, 16}) {
        c.dag.add_task(work, 1);
    }
    c.dag.add_task(8, 2);
    c.dag.add_task(1, 2);
    c.dag.add_dependency(2, 3, 2);
    c.dag.add_dependency(0, 4, 2);
    c.dag.add_dependency(1, 4, 2);
    for (int p = 0; p < 3; ++p) {
        c.ps.add_processor(4, 1, 0);
    }
    c.ps.add_processor(1, 2, 1);
    c.net.add_node("senders");
    c.net.add_node("receiver");
    c.net.add_link(0, 1, 1, 0);
    c.net.add_link(0, 1, 1, 0);
    c.fixed = {{1, 2, 0, 3, 3}, {{2}, {0}, {1}, {3, 4}}};
    return c;
}

}  // namespace step45
