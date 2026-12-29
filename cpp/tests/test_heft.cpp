#include "hcds/heft_scheduler.h"
#include "hcds/simulator.h"
#include "test_support.h"

#include <iostream>
#include <stdexcept>
#include <vector>

using namespace hcds;
using namespace test;

namespace {

StaticCommunicationCosts two_processors(double bandwidth, double startup) {
    return StaticCommunicationCosts(
        {{0, bandwidth}, {bandwidth, 0}}, {startup, startup});
}

void empty_and_failures() {
    const HeftScheduler scheduler;
    ProcessorSet processors;
    processors.add_processor(1, 100, 0);
    const StaticCommunicationCosts single({{0}}, {0});

    const auto empty = scheduler.schedule(Dag{}, processors, single);
    check(empty.plan.processor_for_task.empty() && empty.upward_ranks.empty() &&
              empty.scheduling_order.empty() && empty.predicted_makespan == 0.0,
          "empty DAG");

    Dag task;
    task.add_task(1, 10);
    rejects<std::invalid_argument>(
        [&] { scheduler.schedule(task, processors, two_processors(1, 0)); },
        "matrix size");

    ProcessorSet none;
    rejects<std::invalid_argument>(
        [&] { scheduler.schedule(task, none, single); }, "empty processor set");

    ProcessorSet tiny;
    tiny.add_processor(1, 4, 0);
    rejects<std::domain_error>(
        [&] { scheduler.schedule(task, tiny, single); }, "no feasible memory");

    Dag cyclic;
    cyclic.add_task(1, 0);
    cyclic.add_task(1, 0);
    cyclic.add_dependency(0, 1, 0);
    cyclic.add_dependency(1, 0, 0);
    rejects<std::runtime_error>(
        [&] { scheduler.schedule(cyclic, processors, single); }, "cycle");
}

void chain_and_ties() {
    const HeftScheduler scheduler;
    ProcessorSet processors;
    processors.add_processor(10, 100, 0);
    processors.add_processor(5, 100, 1);
    const auto comm = two_processors(10, 0);

    Dag chain;
    chain.add_task(20, 10);
    chain.add_task(10, 10);
    chain.add_dependency(0, 1, 10);

    const auto result = scheduler.schedule(chain, processors, comm);
    check(result.upward_ranks == std::vector<double>{5.5, 1.5}, "chain ranks");
    check(result.scheduling_order == std::vector<TaskId>{0, 1}, "chain order");
    check(result.plan.processor_for_task == std::vector<ProcessorId>{0, 0},
          "chain mapping");
    check(result.start_times == std::vector<double>{0.0, 2.0}, "chain starts");
    check(result.finish_times == std::vector<double>{2.0, 3.0}, "chain finishes");
    check(result.predicted_makespan == 3.0, "chain predicted makespan");

    ProcessorSet twins;
    twins.add_processor(10, 100, 0);
    twins.add_processor(10, 100, 1);
    Dag single;
    single.add_task(20, 10);
    const auto tied = scheduler.schedule(single, twins, comm);
    check(tied.plan.processor_for_task == std::vector<ProcessorId>{0},
          "equal EFT keeps smaller processor ID");
    check(tied.finish_times == std::vector<double>{2.0}, "tied finish");
}

void zero_cost_and_memory() {
    const HeftScheduler scheduler;
    ProcessorSet twins;
    twins.add_processor(10, 100, 0);
    twins.add_processor(10, 100, 1);
    const auto comm = two_processors(10, 0);

    Dag zero;
    zero.add_task(20, 10);
    zero.add_task(10, 10);
    zero.add_dependency(0, 1, 0);
    const auto local = scheduler.schedule(zero, twins, comm);
    check(local.plan.processor_for_task == std::vector<ProcessorId>{0, 0},
          "equal EFT keeps the smaller processor ID");
    check(local.start_times[1] == 2.0 && local.finish_times[1] == 3.0,
          "zero-cost dependency still waits for predecessor");

    ProcessorSet mixed;
    mixed.add_processor(10, 100, 0);
    mixed.add_processor(20, 10, 1);
    Dag split;
    split.add_task(20, 20);
    split.add_task(20, 10);
    split.add_dependency(0, 1, 0);
    const auto moved = scheduler.schedule(split, mixed, comm);
    check(moved.plan.processor_for_task == std::vector<ProcessorId>{0, 1},
          "zero-cost successor can move");
    check(moved.start_times == std::vector<double>{0.0, 2.0} &&
              moved.finish_times == std::vector<double>{2.0, 3.0},
          "remote zero-cost successor still waits");

    ProcessorSet limited;
    limited.add_processor(100, 5, 0);
    limited.add_processor(10, 100, 1);
    Dag heavy;
    heavy.add_task(20, 10);
    const auto placed = scheduler.schedule(heavy, limited, comm);
    check(placed.plan.processor_for_task == std::vector<ProcessorId>{1},
          "skip memory-infeasible processor");
    check(placed.finish_times == std::vector<double>{2.0}, "feasible processor time");

    // 前驱只能在 P1 上运行。零工作量后继在两台机器上均为 2 s 完成。
    Dag instant;
    instant.add_task(0, 0);
    instant.add_task(20, 10);
    instant.add_dependency(1, 0, 0);
    const auto tied = scheduler.schedule(instant, limited, comm);
    check(tied.scheduling_order == std::vector<TaskId>{1, 0} &&
              tied.plan.processor_for_task == std::vector<ProcessorId>{0, 1},
          "equal EFT prefers smaller ID even when predecessor is on P1");
    check(tied.start_times[0] == 2 && tied.finish_times[0] == 2 &&
              tied.predicted_makespan == 2, "zero work still records planned time");
}

void insertion_before_later_reservation() {
    const HeftScheduler scheduler;
    ProcessorSet processors;
    processors.add_processor(1, 100, 0);
    processors.add_processor(2, 100, 1);
    const auto comm = two_processors(1, 0);

    // T0 高秩先占快处理器；T3 随后继续占快处理器；
    // T1 因前驱完成较晚，落到慢处理器的 [6,8)；
    // T2 最后放置，插入 T1 之前的空隙 [0,1)。
    Dag dag;
    dag.add_task(12, 0);
    dag.add_task(2, 0);
    dag.add_task(1, 0);
    dag.add_task(13, 0);
    dag.add_dependency(0, 1, 0);

    const auto result = scheduler.schedule(dag, processors, comm);
    check(result.upward_ranks == std::vector<double>{10.5, 1.5, 0.75, 9.75},
          "insertion ranks");
    check(result.scheduling_order == std::vector<TaskId>{0, 3, 1, 2},
          "insertion order");
    check(result.plan.processor_for_task == std::vector<ProcessorId>{1, 0, 0, 1},
          "insertion mapping");
    check(result.start_times == std::vector<double>{0.0, 6.0, 0.0, 6.0},
          "later task inserts before reserved slot");
    check(result.finish_times == std::vector<double>{6.0, 8.0, 1.0, 12.5},
          "insertion finish times");
    check(result.predicted_makespan == 12.5, "insertion predicted makespan");
    check(result.plan.execution_order == std::vector<std::vector<TaskId>>{{2, 1}, {0, 3}},
          "execution follows inserted slots, not placement order");
    NetworkTopology net;
    net.add_node("p0");
    net.add_node("p1");
    const auto replay = Simulator{}.run(dag, processors, net, result.plan);
    check(replay.tasks[2].start_time_s == 0 && replay.tasks[1].start_time_s == 6,
          "replay preserves insertion");
}

void same_start_keeps_dependencies() {
    ProcessorSet processors;
    processors.add_processor(1, 1, 0);
    NetworkTopology net;
    net.add_node("p0");
    Dag dag;
    dag.add_task(1, 0);
    dag.add_task(0, 0);
    dag.add_task(0, 0);
    dag.add_dependency(2, 1, 0);
    dag.add_dependency(1, 0, 0);
    const StaticCommunicationCosts single({{0}}, {0});
    const auto result = HeftScheduler{}.schedule(dag, processors, single);
    check(result.plan.execution_order == std::vector<std::vector<TaskId>>{{2, 1, 0}},
          "same-start zero tasks retain topological order");
    const auto replay = Simulator{}.run(dag, processors, net, result.plan);
    check(replay.tasks[0].start_time_s == 0 && replay.makespan_s == 1,
          "zero tasks release their slot within the same timestamp");
}

void insertion_spans_zero_work() {
    ProcessorSet processors;
    processors.add_processor(1, 50, 0);
    processors.add_processor(1, 100, 1);
    NetworkTopology net;
    net.add_node("p0");
    net.add_node("p1");
    Dag dag;
    dag.add_task(2, 100);
    dag.add_task(0, 50);
    dag.add_task(8, 100);
    dag.add_task(4, 50);
    dag.add_dependency(0, 1, 0);
    dag.add_dependency(1, 2, 0);

    // T1 的零长度预约不占区间。后来放置的 T3 可以覆盖其计划起点。
    const auto result = HeftScheduler{}.schedule(dag, processors, two_processors(1, 0));
    check(result.start_times[1] == 2 && result.predicted_makespan == 10 &&
              result.plan.execution_order[0] == std::vector<TaskId>{3, 1},
          "positive interval spans a zero-work point");
    const auto replay = Simulator{}.run(dag, processors, net, result.plan);
    check(replay.tasks[1].ready_time_s == 2 && replay.tasks[1].start_time_s == 4 &&
              replay.tasks[2].start_time_s == 4 && replay.makespan_s == 12,
          "zero work still needs a free slot in replay");
}

void replay_mapping() {
    ProcessorSet processors;
    processors.add_processor(10, 100, 0);
    processors.add_processor(5, 100, 1);
    NetworkTopology net;
    const auto n0 = net.add_node("p0");
    const auto n1 = net.add_node("p1");
    net.add_link(n0, n1, 10, 0);
    net.add_link(n1, n0, 10, 0);

    Dag chain;
    chain.add_task(20, 10);
    chain.add_task(10, 10);
    chain.add_dependency(0, 1, 10);

    const auto plan = HeftScheduler{}.schedule(
        chain, processors, two_processors(10, 0)).plan;
    const auto simulated = Simulator{}.run(chain, processors, net, plan);
    check(simulated.tasks[0].processor_id == 0 && simulated.tasks[1].processor_id == 0,
          "simulator keeps HEFT mapping");
    check(simulated.makespan_s == 3.0, "same-processor chain needs no transfer");
}

void join_waits_for_last_input() {
    ProcessorSet processors;
    processors.add_processor(1, 100, 0);
    processors.add_processor(2, 50, 1);
    Dag dag;
    dag.add_task(4, 100);
    dag.add_task(6, 50);
    dag.add_task(4, 50);
    dag.add_dependency(0, 2, 1);
    dag.add_dependency(1, 2, 2);

    // P0 和 P1 的输入均在 5 s 到齐，EFT 分别为 9 s 和 7 s。
    const auto result = HeftScheduler{}.schedule(dag, processors, two_processors(1, 0));
    check(result.upward_ranks == std::vector<double>{8, 9.5, 3}, "join ranks");
    check(result.scheduling_order == std::vector<TaskId>{1, 0, 2}, "join order");
    check(result.plan.processor_for_task == std::vector<ProcessorId>{0, 1, 1}, "join mapping");
    check(result.start_times == std::vector<double>{0, 0, 5} &&
              result.finish_times == std::vector<double>{4, 3, 7} &&
              result.predicted_makespan == 7, "join placement");

    NetworkTopology net;
    net.add_node("p0");
    net.add_node("p1");
    net.add_link(0, 1, 1, 0);
    const auto replay = Simulator{}.run(dag, processors, net, result.plan);
    check(replay.transfers.size() == 1 && replay.transfers[0].source_task_id == 0 &&
              replay.transfers[0].destination_task_id == 2, "join remote input");
    check(replay.tasks[2].ready_time_s == 5 && replay.makespan_s == 7, "join replay");

    // 只改变模拟网络，不重新规划。T2 可以早于或晚于 5 s 启动。
    const auto replay_at = [&](double bandwidth) {
        NetworkTopology changed;
        changed.add_node("p0");
        changed.add_node("p1");
        changed.add_link(0, 1, bandwidth, 0);
        return Simulator{}.run(dag, processors, changed, result.plan);
    };
    const auto fast = replay_at(2);
    const auto slow = replay_at(0.5);
    check(fast.tasks[2].start_time_s == 4.5 && fast.makespan_s == 6.5,
          "earlier data allows earlier start");
    check(slow.tasks[2].start_time_s == 6 && slow.makespan_s == 8,
          "delayed data postpones start");
}

void mapping_does_not_enforce_planned_order() {
    ProcessorSet processors;
    processors.add_processor(1, 100, 0);
    processors.add_processor(2, 50, 1);
    Dag dag;
    dag.add_task(2, 100);
    dag.add_task(4, 100);
    dag.add_task(8, 50);
    dag.add_dependency(1, 2, 1);

    // 仅传映射时，同刻就绪且 ID 较小的 T0 会在 P0 上抢先启动。
    const auto result = HeftScheduler{}.schedule(dag, processors, two_processors(1, 0));
    check(result.scheduling_order == std::vector<TaskId>{1, 2, 0}, "rank differs from ID");
    check(result.plan.processor_for_task == std::vector<ProcessorId>{0, 0, 1}, "replay mapping");
    check(result.finish_times == std::vector<double>{6, 4, 9} &&
              result.predicted_makespan == 9, "last planned task is not last to finish");
    NetworkTopology net;
    net.add_node("p0");
    net.add_node("p1");
    net.add_link(0, 1, 1, 0);
    const auto ordered = Simulator{}.run(dag, processors, net, result.plan);
    check(ordered.tasks[1].start_time_s == 0 && ordered.tasks[0].start_time_s == 4 &&
              ordered.tasks[2].start_time_s == 5 && ordered.makespan_s == 9,
          "HEFT order sends remote input first");
    const SimulationPlan mapping_only{result.plan.processor_for_task};
    const auto replay = Simulator{}.run(dag, processors, net, mapping_only);
    check(replay.tasks[0].start_time_s == 0 && replay.tasks[1].start_time_s == 2 &&
              replay.tasks[2].start_time_s == 7 && replay.makespan_s == 11,
          "common dispatch delays the remote input by two seconds");
    std::cout << "HEFT planned / ordered / mapping-only: " << result.predicted_makespan
              << " / " << ordered.makespan_s << " / " << replay.makespan_s << " s\n";
}

}  // namespace

int main() try {
    empty_and_failures();
    chain_and_ties();
    zero_cost_and_memory();
    insertion_before_later_reservation();
    same_start_keeps_dependencies();
    insertion_spans_zero_work();
    replay_mapping();
    join_waits_for_last_input();
    mapping_does_not_enforce_planned_order();
    std::cout << "HEFT chain makespan: 3 s\n";
    std::cout << "HEFT insertion start: 0 s\n";
    return 0;
} catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
}
