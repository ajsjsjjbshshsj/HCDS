#include "hcds/simulator.h"
#include "hcds/tca_heft_scheduler.h"

#include <iomanip>
#include <iostream>
#include <limits>
#include <string>

using namespace hcds;

namespace {

template<class First, class... Rest>
void row(First first, Rest... rest) {
    static_assert(sizeof...(rest) == 15);
    std::cout << first;
    ((std::cout << ',' << rest), ...);
    std::cout << '\n';
}

void trace(const char* strategy, const TcaHeftResult& planned, const SimulationResult& replay) {
    const auto& order = planned.plan.execution_order;
    for (ProcessorId p = 0; p < order.size(); ++p) {
        for (std::size_t k = 0; k < order[p].size(); ++k) {
            const auto i = order[p][k];
            row(strategy, "plan", "task", i, p, k, "", "", "", "", "", "",
                planned.data_ready_times[i], planned.start_times[i], planned.finish_times[i],
                planned.start_times[i] - planned.data_ready_times[i]);
            const auto& task = replay.tasks[i];
            row(strategy, "replay", "task", i, p, k, "", "", "", "", "", "",
                task.ready_time_s, task.start_time_s, task.finish_time_s,
                task.start_time_s - task.ready_time_s);
        }
    }
    // SimulationResult stores transfers by dependency, not by service order.
    // Only the planner has an explicit commit sequence.
    const auto hops = [&](const std::vector<TransferRecord>& records, bool plan) {
        std::size_t index = 0;
        for (const auto& t : records) {
            const auto src = t.source_task_id;
            double ready = plan ? planned.finish_times[src] : replay.tasks[src].finish_time_s;
            for (std::size_t j = 0; j < t.hops.size(); ++j) {
                const auto& h = t.hops[j];
                row(strategy, plan ? "plan" : "replay", "hop", t.destination_task_id,
                    "", "", src, t.dependency_order, j, h.link_id, t.data_size_bytes,
                    plan ? std::to_string(index++) : "", ready, h.start_time_s, h.finish_time_s,
                    h.waiting_time_s);
                ready = h.finish_time_s;
            }
        }
    };
    hops(planned.reservations, true);
    hops(replay.transfers, false);
}

}  // namespace

int main() try {
    // A,B feed J. C feeds D. D and J require the only large-memory processor.
    Dag dag;
    for (const auto work : {8, 8, 16}) {
        dag.add_task(work, 1);
    }
    dag.add_task(8, 2);
    dag.add_task(1, 2);
    dag.add_dependency(2, 3, 2);
    dag.add_dependency(0, 4, 2);
    dag.add_dependency(1, 4, 2);
    ProcessorSet ps;
    for (int p = 0; p < 3; ++p) {
        ps.add_processor(4, 1, 0);
    }
    ps.add_processor(1, 2, 1);
    NetworkTopology net;
    net.add_node("senders");
    net.add_node("receiver");
    net.add_link(0, 1, 1, 0);
    net.add_link(0, 1, 1, 0);
    const StaticCommunicationCosts costs(std::vector<std::vector<double>>(4, std::vector<double>(4, 1)),
                                         std::vector<double>(4, 0));
    std::cout << std::setprecision(std::numeric_limits<double>::max_digits10);
    row("strategy", "phase", "kind", "task_id", "processor_id", "slot_index", "source_task_id",
        "dependency_order", "hop_index", "link_id", "data_size_bytes", "commit_index",
        "ready_s", "start_s", "finish_s", "wait_s");
    const auto control = TopologyNoQueueScheduler{}.schedule(dag, ps, net, costs);
    const auto full = FullTcaHeftScheduler{}.schedule(dag, ps, net, costs);
    trace("no_queue", control, Simulator{}.run(dag, ps, net, control.plan));
    trace("full", full, Simulator{}.run(dag, ps, net, full.plan));
    return 0;
} catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
}
