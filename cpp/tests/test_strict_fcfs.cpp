#include "hcds/fcfs_scheduler.h"
#include "hcds/simulator.h"
#include "test_support.h"

#include <iostream>
#include <limits>
#include <stdexcept>

using namespace hcds;
using namespace test;

namespace {

struct Case {
    Dag dag;
    ProcessorSet processors;
    NetworkTopology net;

    void host(double capacity, double speed = 1) {
        processors.add_processor(speed, capacity, net.add_node("host"));
    }

    SimulationResult run() const {
        return StrictFcfsScheduler{}.run(dag, processors, net);
    }
};

void memory_blocking() {
    Case s;
    s.host(200, 10);
    s.host(100, 10);
    s.dag.add_task(100, 150);
    s.dag.add_task(50, 150);
    s.dag.add_task(80, 50);
    const auto r = s.run();
    check(r.tasks[0].start_time_s == 0 && r.tasks[1].start_time_s == 10 &&
          r.tasks[1].processor_id == 0 && r.tasks[2].processor_id == 1 &&
          r.tasks[2].ready_time_s == 0 && r.tasks[2].start_time_s == 10 &&
          r.makespan_s == 18, "idle small slot must wait for head to start");
    const auto plan = FcfsScheduler{}.schedule(s.dag, s.processors);
    const auto fixed = Simulator{}.run(s.dag, s.processors, s.net, plan);
    check(fixed.tasks[2].start_time_s == 0 && fixed.makespan_s == 15,
          "static and strict differ even for identical assignments");
    std::cout << "Memory blocking example: static " << fixed.makespan_s
              << " s, strict " << r.makespan_s << " s\n";
}

void same_time_head() {
    Case s;
    s.host(1);
    s.dag.add_task(0, 1);
    s.dag.add_task(1, 1);
    s.dag.add_task(2, 1);
    s.dag.add_dependency(0, 1, 0);
    // 任务 2 已在首轮被选为等待槽的队首，下一轮解锁的 1 不能取代它。
    const auto r = s.run();
    check(r.tasks[1].ready_time_s == 0 && r.tasks[2].start_time_s == 0 &&
          r.tasks[1].start_time_s == 2, "preserve head across micro-rounds");
}

void communication_blocking() {
    Case s;
    s.host(1);
    s.host(5);
    s.host(1);
    s.dag.add_task(1, 1);
    s.dag.add_task(1, 5);
    s.dag.add_task(3, 5);
    s.dag.add_task(1, 1);
    s.dag.add_task(1, 1);
    s.dag.add_dependency(0, 2, 2);
    s.dag.add_dependency(1, 3, 0);
    s.dag.add_dependency(1, 4, 0);
    s.net.add_link(0, 1, 1, 0);
    for (int i = 0; i < 10; ++i) {
        const auto r = s.run();
        const auto& hop = r.transfers.at(0).hops.at(0);
        check(hop.start_time_s == 1 && hop.finish_time_s == 3 &&
              r.tasks[2].ready_time_s == 3 && r.tasks[2].start_time_s == 3 &&
              r.tasks[2].finish_time_s == 6, "bound head waits for payload");
        check(r.tasks[3].ready_time_s == 1 && r.tasks[3].start_time_s == 3 &&
              r.tasks[3].processor_id == 0 && r.tasks[4].processor_id == 2 &&
              r.tasks[4].start_time_s == 3 && r.makespan_s == 6,
              "release followers on start, not on binding or completion");
    }
}

void late_binding_and_order() {
    Case s;
    s.host(1);
    s.host(2);
    s.dag.add_task(1, 1);  // P0
    s.dag.add_task(4, 2);  // P1
    s.dag.add_task(1, 1);  // t=4 才可分配
    s.dag.add_task(2, 2);  // t=1 已排队，等待 P1
    s.dag.add_dependency(0, 3, 3);
    s.dag.add_dependency(1, 2, 0);
    s.net.add_link(0, 1, 1, 0);
    const auto r = s.run();
    check(r.transfers.at(0).hops.at(0).start_time_s == 4 &&
          r.tasks[3].start_time_s == 7 && r.tasks[2].ready_time_s == 4 &&
          r.tasks[2].start_time_s == 7 && r.makespan_s == 9, "no transfer before binding");
}

void join_and_contention() {
    Case s;
    s.host(1);
    s.host(1);
    s.host(2);
    s.net.add_node("relay");
    s.net.add_link(0, 3, 1, 0);
    s.net.add_link(1, 3, 1, 0);
    s.net.add_link(3, 2, 1, 0);
    s.dag.add_task(1, 1);
    s.dag.add_task(2, 1);
    s.dag.add_task(1, 2);
    s.dag.add_dependency(1, 2, 1);
    s.dag.add_dependency(0, 2, 1);
    const auto r = s.run();
    check(r.transfers.at(0).hops.at(0).start_time_s == 2 &&
          r.transfers.at(0).hops.at(1).start_time_s == 3 &&
          r.transfers.at(1).hops.at(1).start_time_s == 4 &&
          r.total_link_wait_time_s == 1 && r.total_communication_service_time_s == 4 &&
          r.tasks[2].ready_time_s == 5 && r.makespan_s == 6, "join and shared link");
}

void reachability_and_zero_time() {
    Case s;
    s.host(1);
    s.host(2);
    s.host(2);
    s.dag.add_task(0, 1);
    s.dag.add_task(0, 2);
    s.dag.add_dependency(0, 1, std::numeric_limits<double>::min());
    rejects<std::domain_error>([&] { s.run(); }, "unreachable input");
    s.net.add_link(0, 2, std::numeric_limits<double>::max(), 0);
    const auto r = s.run();
    check(r.tasks[1].processor_id == 2 && r.transfers.size() == 1 &&
          r.transfers[0].hops.at(0).finish_time_s == 0 &&
          r.tasks[1].state == TaskState::Completed && r.makespan_s == 0, "zero round");

    Case local;
    local.host(1);
    local.processors.add_processor(1, 2, 0);
    local.dag.add_task(1, 1);
    local.dag.add_task(1, 2);
    local.dag.add_task(1, 1);
    local.dag.add_dependency(0, 1, 1);
    local.dag.add_dependency(0, 2, 1);
    const auto z = local.run();
    check(z.transfers.size() == 1 && z.transfers[0].hops.empty() &&
          z.tasks[1].start_time_s == 1 && z.tasks[2].start_time_s == 1,
          "shared endpoint and local input");
}

void invalid_cases() {
    Case s;
    check(s.run().tasks.empty(), "empty DAG");
    s.dag.add_task(1, 2);
    rejects<std::domain_error>([&] { s.run(); }, "missing processors");
    s.host(1);
    rejects<std::domain_error>([&] { s.run(); }, "insufficient memory");
    s.dag.add_task(1, 1);
    s.dag.add_dependency(0, 1, 0);
    s.dag.add_dependency(1, 0, 0);
    rejects<std::runtime_error>([&] { s.run(); }, "cycle");
    Case overflow;
    overflow.host(1);
    overflow.dag.add_task(1e20, 1);
    overflow.dag.add_task(1, 1);
    rejects<std::overflow_error>([&] { overflow.run(); }, "lost positive duration");
}

}  // namespace

int main() try {
    memory_blocking();
    same_time_head();
    communication_blocking();
    late_binding_and_order();
    join_and_contention();
    reachability_and_zero_time();
    invalid_cases();
} catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
}
