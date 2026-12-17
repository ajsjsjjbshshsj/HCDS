#include "hcds/fcfs_scheduler.h"
#include "hcds/simulator.h"
#include "test_support.h"

#include <iostream>
#include <limits>
#include <stdexcept>
#include <vector>

using namespace hcds;
using namespace test;

namespace {

void boundary_cases() {
    const FcfsScheduler scheduler;
    ProcessorSet processors;
    Dag dag;
    check(scheduler.schedule(dag, processors).processor_for_task.empty(), "empty DAG");
    dag.add_task(1, 5);
    rejects<std::domain_error>([&] { scheduler.schedule(dag, processors); }, "no processor");
    ProcessorSet single;
    single.add_processor(1, 5, 0);
    check(scheduler.schedule(dag, single).processor_for_task == std::vector<ProcessorId>{0},
          "single task and processor");
    processors.add_processor(1, 4, 0);
    rejects<std::domain_error>([&] { scheduler.schedule(dag, processors); }, "no feasible memory");
    processors.add_processor(1, 5, 1);
    check(scheduler.schedule(dag, processors).processor_for_task == std::vector<ProcessorId>{1},
          "exact memory fit");
    dag.add_task(1, 1);
    dag.add_dependency(0, 1, 0);
    dag.add_dependency(1, 0, 0);
    rejects<std::runtime_error>([&] { scheduler.schedule(dag, processors); }, "cycle");
}

void time_overflow() {
    ProcessorSet processors;
    processors.add_processor(1, 1, 0);
    const auto huge = std::numeric_limits<double>::max();
    for (double work : {huge, 1.0}) {
        Dag dag;
        dag.add_task(huge, 1);
        dag.add_task(work, 1);
        rejects<std::overflow_error>([&] { FcfsScheduler{}.schedule(dag, processors); },
                                     "overflow or lost positive duration");
    }
}

void processor_ties() {
    ProcessorSet processors;
    processors.add_processor(1, 1, 0);
    processors.add_processor(2, 1, 1);
    Dag dag;
    dag.add_task(0, 1);
    dag.add_task(4, 1);
    dag.add_task(2, 1);
    dag.add_task(6, 1);
    dag.add_task(1, 1);
    // P0 在 4 s 空闲，P1 在 1 s 空闲并运行任务 3 到 4 s，最后按 ID 破平局。
    const auto plan = FcfsScheduler{}.schedule(dag, processors);
    check(plan.processor_for_task == std::vector<ProcessorId>{0, 0, 1, 1, 0},
          "zero duration, speed, earliest free and ID ties");
}

void dependency_times() {
    ProcessorSet processors;
    processors.add_processor(1, 2, 0);
    processors.add_processor(1, 1, 1);
    Dag join;
    join.add_task(10, 1);
    join.add_task(1, 1);
    join.add_task(1, 1);
    join.add_dependency(0, 2, 0);
    join.add_dependency(1, 2, 0);
    // 最后处理的前驱预计更早结束。取最大值后两槽均空闲，选 P0。
    check(FcfsScheduler{}.schedule(join, processors).processor_for_task.at(2) == 0,
          "join needs max finish");

    Dag fork;
    fork.add_task(10, 1);
    fork.add_task(1, 1);
    fork.add_task(1, 1);
    fork.add_task(12, 2);
    fork.add_dependency(0, 2, 0);
    fork.add_dependency(1, 3, 0);
    // 任务 2 先入堆，但任务 3 更早可分配且只能用 P0，预约至 22 s。
    // 因而任务 2 在 10 s 选 P1。若按入堆顺序，则任务 2 会误选 P0。
    const FcfsScheduler scheduler;
    for (int i = 0; i < 10; ++i) {
        check(scheduler.schedule(fork, processors).processor_for_task ==
              std::vector<ProcessorId>{0, 1, 1, 0}, "eligible time before ID");
    }
}

void simulate_mapping() {
    NetworkTopology net;
    ProcessorSet processors;
    processors.add_processor(10, 200, net.add_node("large"));
    processors.add_processor(10, 100, net.add_node("small"));
    Dag dag;
    dag.add_task(100, 150);
    dag.add_task(50, 150);
    dag.add_task(30, 50);
    const auto plan = FcfsScheduler{}.schedule(dag, processors);
    check(plan.processor_for_task == std::vector<ProcessorId>{0, 0, 1}, "static mapping");
    const auto result = Simulator{}.run(dag, processors, net, plan);
    check(result.tasks[1].start_time_s == 10 && result.tasks[2].start_time_s == 0 &&
          result.makespan_s == 15, "allocation order does not block a different slot");

    // 任务 3 在 3 s 可分配，只能用 P0。传输需 20 s，晚于 P0 空闲时间。
    dag.add_task(10, 150);
    dag.add_dependency(2, 3, 20);
    const auto with_edge = FcfsScheduler{}.schedule(dag, processors);
    rejects<std::domain_error>([&] { Simulator{}.run(dag, processors, net, with_edge); },
                               "unreachable mapping must be rejected");
    net.add_link(1, 0, 1, 0);
    const auto delayed = Simulator{}.run(dag, processors, net, with_edge);
    check(delayed.tasks[3].ready_time_s == 23 && delayed.tasks[3].start_time_s == 23 &&
          delayed.makespan_s == 24, "simulation must include communication");
}

}  // namespace

int main() try {
    boundary_cases();
    processor_ties();
    dependency_times();
    simulate_mapping();
    time_overflow();
} catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
}
