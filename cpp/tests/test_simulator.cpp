#include "hcds/simulator.h"
#include "test_support.h"

#include <initializer_list>
#include <limits>
#include <vector>

using namespace hcds;
using namespace test;

namespace {

struct Scenario {
    Dag dag;
    ProcessorSet processors;
    NetworkTopology net;
    Simulator simulator;

    Scenario(std::initializer_list<double> work, std::size_t count) {
        for (double mi : work) {
            dag.add_task(mi, 1);
        }
        for (std::size_t i = 0; i < count; ++i) {
            processors.add_processor(1, 1, net.add_node("host"));
        }
    }

    SimulationResult run(const SimulationPlan& plan) const {
        return simulator.run(dag, processors, net, plan);
    }
};

void chain_and_local_edges() {
    Scenario s({2, 3}, 2);
    s.dag.add_dependency(0, 1, 100);
    auto r = s.run({{0, 0}});
    check(r.transfers.empty() && r.tasks.at(1).ready_time_s == 2 &&
          r.tasks[1].start_time_s == 2 && r.makespan_s == 5, "local dependency");
    s.processors.add_processor(2, 1, 0);
    r = s.run({{0, 2}});
    check(r.transfers.at(0).route_nodes == std::vector<NetworkNodeId>{0} &&
          r.transfers[0].route_links.empty() && r.transfers[0].hops.empty() &&
          r.tasks[1].start_time_s == 2 && r.makespan_s == 3.5, "shared endpoint");
    s.net.add_link(0, 1, 10, 0);
    s.net.add_link(0, 1, 50, 0.5);
    s.net.add_link(0, 1, 50, 0.5);
    r = s.run({{0, 1}});
    const auto& hop = r.transfers.at(0).hops.at(0);
    check(hop.link_id == 1 && hop.start_time_s == 2 && hop.finish_time_s == 4.5 &&
          r.tasks[1].ready_time_s == 4.5 && r.tasks[1].start_time_s == 4.5 &&
          r.total_computation_time_s == 5 && r.total_communication_service_time_s == 2.5 &&
          r.total_link_wait_time_s == 0 && r.makespan_s == 7.5, "parallel link selection");

    Scenario zero({3, 1}, 2);
    zero.dag.add_dependency(0, 1, 0);
    r = zero.run({{0, 1}});
    check(r.transfers.empty() && r.tasks[1].ready_time_s == 3 && r.makespan_s == 4,
          "zero bytes still require completion");
}

void diamond() {
    Scenario s({1, 2, 3, 4}, 4);
    s.dag.add_dependency(0, 1, 0);
    s.dag.add_dependency(0, 2, 0);
    s.dag.add_dependency(1, 3, 4);
    s.dag.add_dependency(2, 3, 1);
    s.net.add_link(1, 3, 1, 0);
    s.net.add_link(2, 3, 1, 0);
    const auto r = s.run({{0, 1, 2, 3}});
    check(r.tasks[1].start_time_s == 1 && r.tasks[2].start_time_s == 1, "parallel compute");
    const auto& a = r.transfers.at(0).hops.at(0);
    const auto& b = r.transfers.at(1).hops.at(0);
    check(a.start_time_s == 3 && a.finish_time_s == 7 && b.start_time_s == 4 &&
          b.finish_time_s == 5 && r.total_link_wait_time_s == 0, "independent links");
    check(r.tasks[3].ready_time_s == 7 && r.tasks[3].start_time_s == 7 &&
          r.makespan_s == 11, "join waits for slow transfer from faster task");
}

void processor_competition() {
    Scenario s({4, 2, 3, 1}, 2);
    s.dag.add_dependency(3, 1, 0);
    const auto r = s.run({{0, 0, 0, 1}});
    check(r.tasks[0].start_time_s == 0 && r.tasks[0].finish_time_s == 4 &&
          r.tasks[2].ready_time_s == 0 && r.tasks[2].start_time_s == 4 &&
          r.tasks[1].ready_time_s == 1 && r.tasks[1].start_time_s == 7 &&
          r.makespan_s == 9, "ready time takes precedence over ID");
}

void simultaneous_completions() {
    // P0 先入堆，解锁任务 3。等 P1 也完成后，任务 2 应当先取得 P0。
    Scenario s({2, 2, 1, 4, 3}, 2);
    s.dag.add_dependency(0, 3, 0);
    s.dag.add_dependency(1, 2, 0);
    s.dag.add_dependency(0, 4, 0);
    s.dag.add_dependency(1, 4, 0);
    const auto r = s.run({{0, 1, 0, 0, 1}});
    check(r.tasks[2].start_time_s == 2 && r.tasks[3].ready_time_s == 2 &&
          r.tasks[3].start_time_s == 3 && r.tasks[4].start_time_s == 2 &&
          r.makespan_s == 7, "dispatch only after draining all completions");
}

void compare_runs(const SimulationResult& a, const SimulationResult& b) {
    check(a.makespan_s == b.makespan_s && a.total_computation_time_s == b.total_computation_time_s &&
          a.total_communication_service_time_s == b.total_communication_service_time_s &&
          a.total_link_wait_time_s == b.total_link_wait_time_s &&
          a.tasks.size() == b.tasks.size() && a.transfers.size() == b.transfers.size(), "totals");
    for (const auto& t : a.tasks) {
        const auto& u = b.tasks.at(t.task_id);
        check(t.task_id == u.task_id && t.processor_id == u.processor_id &&
              t.ready_time_s == u.ready_time_s && t.start_time_s == u.start_time_s &&
              t.finish_time_s == u.finish_time_s && t.execution_time_s == u.execution_time_s &&
              t.state == u.state && t.state == TaskState::Completed, "task replay");
    }
    for (std::size_t i = 0; i < a.transfers.size(); ++i) {
        const auto& x = a.transfers[i];
        const auto& y = b.transfers[i];
        check(x.source_task_id == y.source_task_id && x.destination_task_id == y.destination_task_id &&
              x.dependency_order == y.dependency_order && x.data_size_bytes == y.data_size_bytes &&
              x.route_nodes == y.route_nodes && x.route_links == y.route_links &&
              x.hops.size() == y.hops.size(), "route replay");
        for (std::size_t j = 0; j < x.hops.size(); ++j) {
            const auto& h = x.hops[j];
            const auto& k = y.hops[j];
            check(h.link_id == k.link_id && h.start_time_s == k.start_time_s &&
                  h.finish_time_s == k.finish_time_s && h.waiting_time_s == k.waiting_time_s,
                  "hop replay");
        }
    }
}

void bottleneck_and_replay() {
    Scenario s({1, 1, 1, 1}, 4);
    s.dag.add_dependency(1, 2, 2);
    s.dag.add_dependency(0, 3, 2);
    s.net.add_node("in");
    s.net.add_node("out");
    s.net.add_link(0, 4, 2, 0);
    s.net.add_link(1, 4, 2, 0);
    s.net.add_link(4, 5, 1, 0);
    s.net.add_link(5, 2, 2, 0);
    s.net.add_link(5, 3, 2, 0);
    const SimulationPlan plan{{1, 0, 2, 3}};
    const auto r = s.run(plan);
    const auto& first = r.transfers.at(0);
    const auto& second = r.transfers.at(1);
    check(first.route_nodes == std::vector<NetworkNodeId>{1, 4, 5, 3} &&
          first.route_links == std::vector<LinkId>{1, 2, 4} && first.hops.size() == 3 &&
          second.hops.size() == 3, "store-and-forward path");
    check(first.hops[0].start_time_s == 1 && first.hops[0].finish_time_s == 2 &&
          first.hops[1].start_time_s == 2 && first.hops[1].finish_time_s == 4 &&
          first.hops[2].start_time_s == 4 && first.hops[2].finish_time_s == 5, "hop sequence");
    check(second.hops[1].link_id == 2 && second.hops[1].start_time_s == 4 &&
          second.hops[1].finish_time_s == 6 && second.hops[1].waiting_time_s == 2 &&
          r.tasks[3].start_time_s == 5 && r.tasks[2].start_time_s == 7, "shared bottleneck");
    check(r.total_link_wait_time_s == 2 && r.total_communication_service_time_s == 8 &&
          r.total_computation_time_s == 4 && r.makespan_s == 8, "separate service and wait");
    for (int i = 0; i < 10; ++i) {
        compare_runs(r, s.run(plan));
    }
}

void request_order() {
    // 低 ID 的源任务映射到 P2，完成事件后出队。出边也逆目标 ID 添加。
    Scenario s({1, 1, 0, 0, 0}, 2);
    s.processors.add_processor(1, 1, 0);
    s.dag.add_dependency(0, 4, 1);
    s.dag.add_dependency(0, 3, 1);
    s.dag.add_dependency(1, 2, 1);
    s.net.add_link(0, 1, 1, 0);
    const auto r = s.run({{2, 0, 1, 1, 1}});
    check(r.tasks[3].ready_time_s == 2 && r.tasks[4].ready_time_s == 3 &&
          r.tasks[2].ready_time_s == 4, "sort by source then destination");
}

void request_only_on_arrival() {
    for (double time : {1.0, 2.0}) {
        Scenario s({0, time, 0, 0}, 3);
        s.dag.add_dependency(0, 2, 2);
        s.dag.add_dependency(1, 3, 2);
        s.net.add_link(0, 1, 1, 0);
        s.net.add_link(1, 2, 1, 0);
        const auto r = s.run({{0, 1, 2, 2}});
        const auto& relay = r.transfers.at(0).hops.at(1);
        const auto& direct = r.transfers.at(1).hops.at(0);
        if (time == 1) {
            check(direct.start_time_s == 1 && relay.start_time_s == 3 &&
                  relay.waiting_time_s == 1 && r.makespan_s == 5, "reserved downstream too early");
        } else {
            check(relay.start_time_s == 2 && direct.start_time_s == 4 &&
                  direct.waiting_time_s == 2, "merge hop and compute requests before sorting");
        }
    }
}

void zero_duration() {
    Scenario s({}, 1);
    for (TaskId i = 0; i < 2048; ++i) {
        s.dag.add_task(0, 1);
        if (i) {
            s.dag.add_dependency(i - 1, i, 0);
        }
    }
    const auto r = s.run({std::vector<ProcessorId>(2048, 0)});
    check(r.makespan_s == 0 && r.tasks.size() == 2048, "zero chain");
    for (const auto& task : r.tasks) {
        check(task.state == TaskState::Completed && task.finish_time_s == 0, "fixed point");
    }

    // 合法正数据量在极大带宽下除法下溢为零，仍要逐跳产生完成事件。
    Scenario tiny({0, 0}, 3);
    tiny.dag.add_dependency(0, 1, std::numeric_limits<double>::min());
    tiny.net.add_link(0, 1, std::numeric_limits<double>::max(), 0);
    tiny.net.add_link(1, 2, std::numeric_limits<double>::max(), 0);
    const auto z = tiny.run({{0, 2}});
    check(z.transfers.at(0).hops.size() == 2 && z.makespan_s == 0 &&
          z.tasks.at(1).state == TaskState::Completed, "instantaneous multi-hop");
}

// 逐字段核对可观察结果，包含同刻完成的任务和零时长跳。
SimulationResult replay_checked(const Scenario& s, const SimulationPlan& plan) {
    const auto first = s.run(plan);
    for (int i = 0; i < 10; ++i) {
        compare_runs(first, s.run(plan));
    }
    return first;
}

void instant_transfer_competition() {
    // A: Y(3) 直接交付，X(2) 要等下一轮的 HopComplete。二者时间戳相同。
    Scenario s({1, 1, 1, 2}, 3);
    s.dag.add_dependency(0, 2, std::numeric_limits<double>::min());
    s.dag.add_dependency(1, 3, 0);
    s.net.add_link(0, 2, std::numeric_limits<double>::max(), 0);
    const auto r = replay_checked(s, {{0, 1, 2, 2}});
    const auto& hop = r.transfers.at(0).hops.at(0);
    check(r.tasks[0].finish_time_s == 1 && r.tasks[1].finish_time_s == 1 &&
          hop.start_time_s == 1 && hop.finish_time_s == 1, "A: producer and hop times");
    const auto& x = r.tasks[2];
    const auto& y = r.tasks[3];
    check(x.ready_time_s == 1 && y.ready_time_s == 1 && y.start_time_s == 1 &&
          y.finish_time_s == 3 && x.start_time_s == 3 && x.finish_time_s == 4,
          "A: later round must not displace running task");

    const auto ordered = replay_checked(s, {{0, 1, 2, 2}, {{0}, {1}, {2, 3}}});
    check(ordered.tasks[2].start_time_s == 1 && ordered.tasks[3].ready_time_s == 1 &&
              ordered.tasks[3].start_time_s == 2 && ordered.makespan_s == 4,
          "ordered slot waits for its head across rounds at the same time");
}

void instant_multihop_at_nonzero_time() {
    // B: 从非零时刻开始，避免把默认的零时间误当成已交付。
    Scenario s({2, 1}, 4);
    s.dag.add_dependency(0, 1, std::numeric_limits<double>::min());
    for (NetworkNodeId i = 0; i < 3; ++i) {
        s.net.add_link(i, i + 1, std::numeric_limits<double>::max(), 0);
    }
    const auto r = replay_checked(s, {{0, 3}});
    const auto& transfer = r.transfers.at(0);
    check(transfer.data_size_bytes > 0 && transfer.hops.size() == 3 &&
          transfer.route_nodes == std::vector<NetworkNodeId>{0, 1, 2, 3}, "B: three hops");
    for (LinkId i = 0; i < 3; ++i) {
        const auto& h = transfer.hops[i];
        check(h.link_id == i && h.start_time_s == 2 && h.finish_time_s == 2 &&
              h.waiting_time_s == 0, "B: instantaneous hop");
    }
    check(r.tasks[1].ready_time_s == 2 && r.tasks[1].start_time_s == 2 &&
          r.tasks[1].finish_time_s == 3 && r.makespan_s == 3 &&
          r.total_communication_service_time_s == 0 && r.total_link_wait_time_s == 0,
          "B: final delivery");
}

void zero_compute_cross_processor() {
    // C: P0 的零工作量任务不能打断 P1 本轮启动，空闲 P2 则能在下一轮立即启动。
    Scenario s({0, 1, 2, 1}, 3);
    s.dag.add_dependency(0, 1, 0);
    s.dag.add_dependency(0, 3, 0);
    const auto r = replay_checked(s, {{0, 1, 1, 2}});
    check(r.tasks[0].start_time_s == 0 && r.tasks[0].finish_time_s == 0 &&
          r.tasks[2].start_time_s == 0 && r.tasks[2].finish_time_s == 2,
          "C: simultaneous initial dispatch");
    check(r.tasks[1].ready_time_s == 0 && r.tasks[1].start_time_s == 2 &&
          r.tasks[3].ready_time_s == 0 && r.tasks[3].start_time_s == 0 &&
          r.tasks[3].finish_time_s == 1 && r.makespan_s == 3, "C: cross-slot wakeup");
}

void mixed_completions() {
    // D: P1 的计算先入堆。任务 2 还等末跳，必须和直接就绪的 3 一起竞争 P1。
    Scenario s({1, 2, 1, 2}, 2);
    s.net.add_link(0, 1, 1, 0);
    s.dag.add_dependency(0, 2, 1);
    s.dag.add_dependency(1, 3, 0);
    s.dag.add_dependency(1, 2, 0);
    const auto r = replay_checked(s, {{0, 1, 1, 1}});
    check(r.tasks[1].finish_time_s == 2 && r.transfers.at(0).hops.at(0).finish_time_s == 2,
          "D: mixed batch");
    check(r.tasks[2].ready_time_s == 2 && r.tasks[3].ready_time_s == 2 &&
          r.tasks[2].start_time_s == 2 && r.tasks[3].start_time_s == 3 &&
          r.makespan_s == 5, "D: both completion types precede dispatch");
}

void ordered_dispatch() {
    Scenario s({2, 1, 1, 1}, 3);
    s.net.add_link(0, 1, 1, 0);
    s.dag.add_dependency(0, 1, 1);
    const auto r = replay_checked(s, {{0, 1, 1, 2}, {{0}, {1, 2}, {3}}});
    check(r.tasks[1].ready_time_s == 3 && r.tasks[1].start_time_s == 3 &&
              r.tasks[2].ready_time_s == 0 && r.tasks[2].start_time_s == 4,
          "ready follower waits for the local head and retains its true ready time");
    check(r.tasks[3].start_time_s == 0 && r.makespan_s == 5,
          "a blocked slot does not block another processor");
}

void order_validation() {
    Scenario s({1, 1}, 2);
    rejects<std::invalid_argument>([&] { s.run({{0, 0}, {{0, 1}}}); }, "missing slot");
    rejects<std::invalid_argument>([&] { s.run({{0, 0}, {{0}, {}}}); }, "missing task");
    rejects<std::invalid_argument>([&] { s.run({{0, 0}, {{0, 0}, {}}}); }, "duplicate task");
    rejects<std::invalid_argument>([&] { s.run({{0, 0}, {{0, 2}, {}}}); }, "unknown task");
    rejects<std::invalid_argument>([&] { s.run({{0, 1}, {{1}, {0}}}); }, "wrong slot");
    s.dag.add_dependency(0, 1, 0);
    rejects<std::invalid_argument>([&] { s.run({{0, 0}, {{1, 0}, {}}}); }, "reversed edge");
    check(s.run({{0, 0}, {{0, 1}, {}}}).makespan_s == 2, "redundant edge and unused slot");

    // 依赖 0→1、2→3，槽顺序 3→0、1→2，合起来成环。
    Scenario cycle({0, 0, 0, 0}, 2);
    cycle.dag.add_dependency(0, 1, 0);
    cycle.dag.add_dependency(2, 3, 0);
    rejects<std::invalid_argument>(
        [&] { cycle.run({{0, 1, 1, 0}, {{3, 0}, {1, 2}}}); }, "cross-slot cycle");
}

void validation() {
    Scenario empty({}, 0);
    check(empty.run({}).makespan_s == 0, "empty graph");
    Scenario s({1, 2}, 2);
    rejects<std::invalid_argument>([&] { s.run({{0}}); }, "short plan");
    rejects<std::invalid_argument>([&] { s.run({{0, 0, 0}}); }, "long plan");
    rejects<std::out_of_range>([&] { s.run({{0, 2}}); }, "processor ID");
    s.processors.add_processor(2, 0, 0);
    rejects<std::domain_error>([&] { s.run({{0, 2}}); }, "memory");
    s.dag.add_dependency(0, 1, 1);
    rejects<std::domain_error>([&] { s.run({{0, 1}}); }, "unreachable");
    s.processors.add_processor(2, 1, 99);
    rejects<std::out_of_range>([&] { s.run({{0, 0}}); }, "invalid endpoint");
    Scenario cycle({1, 1}, 1);
    cycle.dag.add_dependency(0, 1, 0);
    cycle.dag.add_dependency(1, 0, 0);
    rejects<std::runtime_error>([&] { cycle.run({{0, 0}}); }, "cycle");

    const auto huge = std::numeric_limits<double>::max();
    Scenario compute({huge, huge}, 2);
    rejects<std::overflow_error>([&] { compute.run({{0, 0}}); }, "finish overflow");
    rejects<std::overflow_error>([&] { compute.run({{0, 1}}); }, "compute sum overflow");
    Scenario precision({1e20, 1}, 1);
    rejects<std::overflow_error>([&] { precision.run({{0, 0}}); }, "lost duration");
    Scenario service({0, 0, 0}, 3);
    service.net.add_link(0, 1, 1, 0);
    service.net.add_link(0, 2, 1, 0);
    service.dag.add_dependency(0, 1, huge);
    service.dag.add_dependency(0, 2, huge);
    rejects<std::overflow_error>([&] { service.run({{0, 1, 2}}); }, "service sum overflow");

    // 四跳依次服务，总服务时长仍有限，累计等待为单跳时长的 0 + 1 + 2 + 3 倍。
    Scenario waits({0, 0, 0, 0, 0}, 2);
    waits.net.add_link(0, 1, 1, 0);
    for (TaskId id = 1; id <= 4; ++id) {
        waits.dag.add_dependency(0, id, huge / 5);
    }
    rejects<std::overflow_error>([&] { waits.run({{0, 1, 1, 1, 1}}); }, "wait sum overflow");
}

}  // namespace

int main() try {
    chain_and_local_edges();
    diamond();
    processor_competition();
    simultaneous_completions();
    bottleneck_and_replay();
    request_order();
    request_only_on_arrival();
    zero_duration();
    instant_transfer_competition();
    instant_multihop_at_nonzero_time();
    zero_compute_cross_processor();
    mixed_completions();
    ordered_dispatch();
    order_validation();
    validation();
} catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
}
