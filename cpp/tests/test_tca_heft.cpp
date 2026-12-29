#include "hcds/tca_heft_scheduler.h"
#include "hcds/heft_scheduler.h"
#include "hcds/simulator.h"
#include "test_support.h"

using namespace hcds;
using namespace test;

namespace {

StaticCommunicationCosts rank_costs(std::size_t n) {
    return StaticCommunicationCosts(std::vector<std::vector<double>>(n, std::vector<double>(n, 1)),
                                    std::vector<double>(n, 0));
}

// Two fast producers finish at 1. P2 needs 1 + 2 seconds per input,
// P3 needs 4. Only the overlap of the last links changes between cases.
void join(bool shared, bool allow_alternative) {
    Dag dag;
    dag.add_task(4, 1);
    dag.add_task(4, 1);
    dag.add_task(4, 2);
    dag.add_dependency(1, 2, 2);
    dag.add_dependency(0, 2, 2);
    ProcessorSet ps;
    ps.add_processor(4, 1, 0);
    ps.add_processor(4, 1, 1);
    ps.add_processor(1, 2, 2);
    ps.add_processor(1, allow_alternative ? 2 : 1, 3);
    NetworkTopology net;
    for (const auto name : {"A", "B", "J", "alternative", "switch", "other"}) {
        net.add_node(name);
    }
    net.add_link(0, 4, 2, 0);
    net.add_link(1, shared ? 4 : 5, 2, 0);
    net.add_link(4, 2, 1, 0);
    net.add_link(5, 2, 1, 0);
    net.add_link(0, 3, 1, 2);
    net.add_link(1, 3, 1, 2);
    const auto costs = rank_costs(4);
    const auto heft = HeftScheduler{}.schedule(dag, ps, costs);
    const auto simple = TopologyNoQueueScheduler{}.schedule(dag, ps, net, costs);
    const auto full = FullTcaHeftScheduler{}.schedule(dag, ps, net, costs);
    check(simple.upward_ranks == heft.upward_ranks && full.upward_ranks == heft.upward_ranks &&
              simple.scheduling_order == heft.scheduling_order &&
              full.scheduling_order == heft.scheduling_order, "same HEFT task priority");
    check(simple.plan.processor_for_task == std::vector<ProcessorId>{0, 1, 2} &&
              simple.data_ready_times[2] == 4 && simple.predicted_makespan == 8 &&
              simple.reservations.empty(), "no-queue predicts independent arrivals");
    const auto& trials = full.trials[2];
    check(trials.size() == (allow_alternative ? 2u : 1u) && trials[0].processor_id == 2 &&
              trials[0].data_ready_time_s == (shared ? 6 : 4) &&
              trials[0].finish_time_s == (shared ? 10 : 8), "P2 trial with both inputs");
    if (allow_alternative) {
        check(trials[1].processor_id == 3 && trials[1].finish_time_s == 9,
              "P3 uses independent paths");
    }
    const bool move = shared && allow_alternative;
    const double expected = move ? 9 : (shared ? 10 : 8);
    check(full.plan.processor_for_task == std::vector<ProcessorId>{0, 1, move ? 3u : 2u} &&
              full.start_times[2] == expected - 4 && full.predicted_makespan == expected,
          "only a shared last hop changes the preferred processor");
    check(full.reservations.size() == 2, "only two committed transfers");
    const auto& a = full.reservations[0];
    const auto& b = full.reservations[1];
    check(a.source_task_id == 0 && b.source_task_id == 1 && b.destination_task_id == 2 &&
              b.dependency_order == 0 && b.data_size_bytes == 2, "source ID order");
    if (move) {
        check(a.route_links == std::vector<LinkId>{4} && b.route_links == std::vector<LinkId>{5},
              "no rejected P2 route in committed plan");
    } else {
        check(a.route_links == std::vector<LinkId>{0, 2} &&
                  b.route_links == std::vector<LinkId>{1, shared ? 2u : 3u},
              "fixed route identities");
        check(a.hops.size() == 2 && b.hops.size() == 2 &&
                  a.hops[0].start_time_s == 1 && a.hops[0].finish_time_s == 2 &&
                  b.hops[0].finish_time_s == 2 && a.hops[1].start_time_s == 2 &&
                  a.hops[1].finish_time_s == 4 && b.hops[1].start_time_s == (shared ? 4 : 2) &&
                  b.hops[1].waiting_time_s == (shared ? 2 : 0) &&
                  b.hops[1].finish_time_s == expected - 4, "store-and-forward and exclusivity");
    }
    const auto replay = Simulator{}.run(dag, ps, net, full.plan);
    const auto control = Simulator{}.run(dag, ps, net, simple.plan);
    check(replay.makespan_s == expected && control.makespan_s == (shared ? 10 : 8) &&
              control.total_link_wait_time_s == (shared ? 2 : 0), "both replays pay queueing");
    std::cout << (shared ? "shared" : "independent") << (allow_alternative ? "" : " forced")
              << " no-queue/full (plan,replay): " << simple.predicted_makespan << ","
              << control.makespan_s << " / " << full.predicted_makespan << ","
              << replay.makespan_s << " s\n";
}

// Both destination processors share the same endpoint. Even a fully feasible
// loser reserves the winner's physical link during its trial.
void rejected_candidate(bool faster_first) {
    Dag dag;
    dag.add_task(4, 1);
    dag.add_task(2, 2);
    dag.add_task(2, 2);
    dag.add_dependency(0, 1, 2);
    dag.add_dependency(0, 2, 2);
    ProcessorSet ps;
    ps.add_processor(faster_first ? 2 : 1, 2, 0);
    ps.add_processor(faster_first ? 1 : 2, 2, 0);
    ps.add_processor(4, 1, 1);
    NetworkTopology net;
    net.add_node("target");
    net.add_node("source");
    net.add_link(1, 0, 1, 0);
    const ProcessorId fast = faster_first ? 0 : 1;
    const auto full = FullTcaHeftScheduler{}.schedule(dag, ps, net, rank_costs(3));
    check(full.plan.processor_for_task == std::vector<ProcessorId>{2, fast, fast},
          "winner independent of losing candidate order");
    check(full.trials[1].size() == 2 && full.trials[2].size() == 2, "all positions tried");
    for (ProcessorId p = 0; p < 2; ++p) {
        check(full.trials[1][p].data_ready_time_s == 3 && full.trials[2][p].data_ready_time_s == 5,
              "both trials see identical prefix and only one earlier reservation");
    }
    check(full.reservations.size() == 2 && full.reservations[0].hops[0].start_time_s == 1 &&
              full.reservations[1].hops[0].start_time_s == 3 &&
              full.reservations[1].dependency_order == 1 && full.predicted_makespan == 6,
          "no speculative link or processor use survives");
    check(Simulator{}.run(dag, ps, net, full.plan).makespan_s == 6, "same-endpoint alternatives");
}

void unreachable_after_first_input() {
    Dag dag;
    dag.add_task(4, 1);
    dag.add_task(4, 1);
    dag.add_task(1, 2);
    dag.add_dependency(0, 2, 1);
    dag.add_dependency(1, 2, 1);
    ProcessorSet ps;
    ps.add_processor(1, 2, 0);
    ps.add_processor(1, 2, 1);
    ps.add_processor(4, 1, 2);
    ps.add_processor(4, 1, 3);
    NetworkTopology net;
    for (const auto name : {"dead end for B", "join", "A", "B"}) {
        net.add_node(name);
    }
    net.add_link(2, 0, 1, 0);
    net.add_link(0, 1, 1, 0);
    const auto costs = rank_costs(4);
    rejects<std::domain_error>([&] { FullTcaHeftScheduler{}.schedule(dag, ps, net, costs); },
                               "all candidates unreachable");
    rejects<std::domain_error>([&] { TopologyNoQueueScheduler{}.schedule(dag, ps, net, costs); },
                               "control also rejects unreachable inputs");
    net.add_link(3, 1, 1, 0);
    // The P0 trial reserves 2 -> 0 for A before noticing B cannot reach 0.
    // P1 must still be able to use 2 -> 0 at t=1, then 0 -> 1 at t=2.
    const auto full = FullTcaHeftScheduler{}.schedule(dag, ps, net, costs);
    const auto control = TopologyNoQueueScheduler{}.schedule(dag, ps, net, costs);
    check(full.trials[2].size() == 1 && full.trials[2][0].processor_id == 1 &&
              full.plan.processor_for_task == std::vector<ProcessorId>{2, 3, 1} &&
              control.plan.processor_for_task == full.plan.processor_for_task,
          "discard only the unreachable position");
    check(full.reservations.size() == 2 &&
              full.reservations[0].route_nodes == std::vector<NetworkNodeId>{2, 0, 1} &&
              full.reservations[0].hops[0].start_time_s == 1 && full.start_times[2] == 3 &&
              full.predicted_makespan == 4 && control.predicted_makespan == 4,
          "failed trial does not leak its first hop");
}

void prefix_gaps_and_ordered_replay() {
    Dag dag;
    dag.add_task(8, 1);   // A
    dag.add_task(8, 1);   // B
    dag.add_task(16, 1);  // C
    dag.add_task(8, 2);   // D
    dag.add_task(1, 2);   // J
    dag.add_dependency(2, 3, 2);
    dag.add_dependency(0, 4, 2);
    dag.add_dependency(1, 4, 2);
    ProcessorSet ps;
    for (int i = 0; i < 3; ++i) {
        ps.add_processor(4, 1, 0);
    }
    ps.add_processor(1, 2, 1);
    NetworkTopology net;
    net.add_node("senders");
    net.add_node("receiver");
    net.add_link(0, 1, 1, 0);
    net.add_link(0, 1, 1, 0);  // Identical idle link must not attract queued traffic.
    const auto costs = rank_costs(4);
    const FullTcaHeftScheduler scheduler;
    const auto full = scheduler.schedule(dag, ps, net, costs);
    check(full.scheduling_order == std::vector<TaskId>{2, 3, 0, 1, 4} &&
              full.plan.processor_for_task == std::vector<ProcessorId>{1, 2, 0, 3, 3},
          "placement prefix");
    const auto& transfers = full.reservations;
    check(transfers.size() == 3 && transfers[0].source_task_id == 2 &&
              transfers[1].source_task_id == 0 && transfers[2].source_task_id == 1,
          "commit order is independent of link start order");
    for (const auto& transfer : transfers) {
        check(transfer.route_links == std::vector<LinkId>{0} && transfer.hops.size() == 1,
              "fixed first parallel link");
    }
    // C -> D occupies [4,6). A -> J fits exactly before it. B -> J must
    // skip A's tentative slot and then recheck C's committed slot.
    check(transfers[0].hops[0].start_time_s == 4 && transfers[0].hops[0].finish_time_s == 6 &&
              transfers[1].hops[0].start_time_s == 2 && transfers[1].hops[0].finish_time_s == 4 &&
              transfers[2].hops[0].start_time_s == 6 && transfers[2].hops[0].waiting_time_s == 4,
          "earliest gap across committed and pending reservations");
    check(full.data_ready_times[4] == 8 && full.start_times[4] == 14 &&
              full.plan.execution_order[3] == std::vector<TaskId>{3, 4} &&
              full.predicted_makespan == 15, "data arrival differs from slot availability");
    const auto replay = Simulator{}.run(dag, ps, net, full.plan);
    check(replay.tasks[4].ready_time_s == 6 && replay.tasks[3].start_time_s == 8 &&
              replay.tasks[4].start_time_s == 16 && replay.makespan_s == 17,
          "execution follows processor order, never planned network reservations");
    const SimulationPlan mapping_only{full.plan.processor_for_task};
    const auto free = Simulator{}.run(dag, ps, net, mapping_only);
    check(free.tasks[4].start_time_s == 6 && free.makespan_s == 16,
          "dropping the slot order changes replay");
    const auto control = TopologyNoQueueScheduler{}.schedule(dag, ps, net, costs);
    check(control.plan.execution_order[3] == std::vector<TaskId>{4, 3} &&
              control.start_times[4] == 4 && control.predicted_makespan == 14 &&
              Simulator{}.run(dag, ps, net, control.plan).makespan_s == 16,
          "control inserts J before D and still pays real link waiting");
    const auto again = scheduler.schedule(dag, ps, net, costs);
    check(again.plan.execution_order == full.plan.execution_order &&
              again.start_times == full.start_times && again.reservations.size() == 3 &&
              again.reservations[2].hops[0].start_time_s == 6, "repeated calls start clean");
    std::cout << "Full plan / ordered / mapping-only: " << full.predicted_makespan << " / "
              << replay.makespan_s << " / " << free.makespan_s << " s\n";
}

void processor_gap() {
    Dag dag;
    dag.add_task(4, 1);
    dag.add_task(4, 2);
    dag.add_task(1, 2);
    dag.add_dependency(0, 1, 5);
    ProcessorSet ps;
    ps.add_processor(4, 1, 0);
    ps.add_processor(1, 2, 1);
    NetworkTopology net;
    net.add_node("source");
    net.add_node("target");
    net.add_link(0, 1, 1, 0);
    const auto costs = rank_costs(2);
    const auto full = FullTcaHeftScheduler{}.schedule(dag, ps, net, costs);
    const auto control = TopologyNoQueueScheduler{}.schedule(dag, ps, net, costs);
    check(full.scheduling_order == std::vector<TaskId>{0, 1, 2} &&
              full.plan.execution_order[1] == std::vector<TaskId>{2, 1} &&
              full.plan.execution_order == control.plan.execution_order &&
              full.start_times == std::vector<double>{0, 6, 0} &&
              control.start_times == full.start_times, "insert T2 before the future T1 slot");
    const auto replay = Simulator{}.run(dag, ps, net, full.plan);
    check(replay.tasks[2].start_time_s == 0 && replay.makespan_s == 10,
          "replay preserves CPU insertion");
}

void direct_inputs_and_zero_work() {
    ProcessorSet ps;
    ps.add_processor(4, 1, 0);
    ps.add_processor(1, 2, 0);  // distinct processor, same endpoint
    ps.add_processor(1, 3, 1);  // disconnected
    NetworkTopology net;
    net.add_node("shared");
    net.add_node("isolated");
    Dag dag;
    dag.add_task(1, 3);
    dag.add_task(0, 3);
    dag.add_task(1, 2);
    dag.add_task(4, 1);
    dag.add_dependency(3, 2, 9);
    dag.add_dependency(2, 1, 0);
    dag.add_dependency(1, 0, 1);
    const auto costs = rank_costs(3);
    const auto full = FullTcaHeftScheduler{}.schedule(dag, ps, net, costs);
    const auto simple = TopologyNoQueueScheduler{}.schedule(dag, ps, net, costs);
    check(full.plan.processor_for_task == std::vector<ProcessorId>{2, 2, 1, 0} &&
              full.plan.execution_order == std::vector<std::vector<TaskId>>{{3}, {2}, {1, 0}} &&
              full.plan.execution_order == simple.plan.execution_order,
          "zero-work tasks at the same start respect dependencies");
    check(full.reservations.size() == 1 && full.reservations[0].hops.empty() &&
              full.reservations[0].route_nodes == std::vector<NetworkNodeId>{0},
          "only cross-processor positive bytes create a transfer record");
    check(full.data_ready_times == std::vector<double>{2, 2, 1, 0} &&
              simple.data_ready_times == full.data_ready_times &&
              Simulator{}.run(dag, ps, net, full.plan).makespan_s == 3,
          "zero-byte traffic bypasses disconnected links");
}

template<class Scheduler>
void empty_and_invalid(const Scheduler& scheduler) {
    ProcessorSet ps;
    ps.add_processor(1, 1, 0);
    NetworkTopology net;
    net.add_node("P0");
    const auto costs = rank_costs(1);
    Dag dag;
    const auto empty = scheduler.schedule(dag, ps, net, costs);
    check(empty.plan.execution_order.size() == 1 && empty.predicted_makespan == 0 &&
              empty.reservations.empty() && empty.trials.empty(), "empty schedule");
    dag.add_task(1, 1);
    rejects<std::out_of_range>([&] { scheduler.schedule(dag, ps, NetworkTopology{}, costs); },
                               "missing processor endpoint");
    rejects<std::invalid_argument>([&] { scheduler.schedule(dag, ps, net, rank_costs(2)); },
                                   "incompatible rank costs");
    dag.add_task(1, 1);
    dag.add_dependency(0, 1, 1);
    dag.add_dependency(1, 0, 1);
    rejects<std::runtime_error>([&] { scheduler.schedule(dag, ps, net, costs); }, "cyclic DAG");

    Dag large;
    large.add_task(1, 2);
    rejects<std::domain_error>([&] { scheduler.schedule(large, ps, net, costs); },
                               "no memory-feasible processor");
    ps.add_processor(2, 1, 1);
    net.add_node("P1");
    net.add_link(1, 0, 1, 0);
    Dag precision;
    precision.add_task(2e20, 1);
    precision.add_task(0, 1);
    precision.add_dependency(0, 1, 1);
    rejects<std::overflow_error>([&] { scheduler.schedule(precision, ps, net, rank_costs(2)); },
                                 "positive hop duration cannot disappear at a huge timestamp");
}

}  // namespace

int main() try {
    join(false, true);
    join(true, false);
    join(true, true);
    rejected_candidate(false);
    rejected_candidate(true);
    unreachable_after_first_input();
    prefix_gaps_and_ordered_replay();
    processor_gap();
    direct_inputs_and_zero_work();
    empty_and_invalid(TopologyNoQueueScheduler{});
    empty_and_invalid(FullTcaHeftScheduler{});
    return 0;
} catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
}
