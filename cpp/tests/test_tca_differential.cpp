#include "hcds/heft_scheduler.h"
#include "hcds/link_reservation_table.h"
#include "hcds/simulator.h"
#include "hcds/tca_heft_scheduler.h"
#include "test_support.h"

#include <algorithm>
#include <random>
#include <utility>

using namespace hcds;
using namespace test;

namespace {

// Independent reference: copy the simulator's complete reservation table
// for each position. Use the two known star links instead of running Dijkstra.
std::size_t verify(const Dag& dag, const ProcessorSet& ps, const NetworkTopology& net,
                   const TcaHeftResult& actual, bool reserve) {
    const auto n = dag.tasks().size();
    std::vector<ProcessorId> assignment(n);
    std::vector<double> finish(n);
    std::vector<std::vector<std::pair<double, double>>> slots(ps.size());
    LinkReservationTable committed(net.link_count());
    std::size_t checked = 0;
    for (const auto i : actual.scheduling_order) {
        const auto& task = dag.tasks()[i];
        std::size_t k = 0;
        double best = inf;
        auto winner = committed;
        for (ProcessorId p = 0; p < ps.size(); ++p) {
            if (!ps.is_memory_feasible(p, task.memory_demand_mb)) {
                continue;
            }
            auto branch = committed;
            double ready = 0;
            for (TaskId from = 0; from < i; ++from) {
                for (const auto& edge : dag.adjacency()[from]) {
                    if (edge.to != i) {
                        continue;
                    }
                    double time = finish[from];
                    if (assignment[from] != p && edge.data_size_bytes > 0) {
                        for (const LinkId id : {2 * assignment[from], 2 * p + 1}) {
                            const double t = net.get_link(id).service_time_s(edge.data_size_bytes);
                            time = reserve ? branch.reserve(id, time, t).finish_time_s : time + t;
                        }
                    }
                    ready = std::max(ready, time);
                }
            }
            const double duration = ps.execution_time(task, p);
            double start = ready;
            for (const auto& interval : slots[p]) {
                if (start + duration <= interval.first) {
                    break;
                }
                start = std::max(start, interval.second);
            }
            const auto& recorded = actual.trials.at(i).at(k++);
            check(recorded.processor_id == p && recorded.data_ready_time_s == ready &&
                      recorded.start_time_s == start && recorded.finish_time_s == start + duration,
                  "candidate differs from full-copy simulation");
            if (start + duration < best) {
                best = start + duration;
                assignment[i] = p;
                winner = std::move(branch);
            }
        }
        check(k == actual.trials[i].size() && assignment[i] == actual.plan.processor_for_task[i] &&
                  best == actual.finish_times[i], "missing trial or wrong minimum EFT");
        checked += k;
        finish[i] = best;
        auto& calendar = slots[assignment[i]];
        calendar.emplace_back(best - ps.execution_time(task, assignment[i]), best);
        std::sort(calendar.begin(), calendar.end());
        committed = std::move(winner);
    }
    check(*std::max_element(finish.begin(), finish.end()) == actual.predicted_makespan,
          "planned makespan");
    const auto replay = Simulator{}.run(dag, ps, net, actual.plan);
    check(replay.tasks.size() == n && replay.makespan_s > 0, "replayable plan");
    return checked;
}

}  // namespace

int main() try {
    NetworkTopology net;
    for (const auto name : {"P0", "P1", "P2", "P3", "switch"}) {
        net.add_node(name);
    }
    ProcessorSet ps;
    for (ProcessorId p = 0; p < 4; ++p) {
        ps.add_processor(1u << p, 8u >> p, p);
        net.add_link(p, 4, 1, p % 2 == 0 ? 0 : 1);
        net.add_link(4, p, 1, 0);
    }
    const StaticCommunicationCosts costs(std::vector<std::vector<double>>(4, std::vector<double>(4, 1)),
                                         std::vector<double>(4, 0));
    std::size_t checked = 0;
    for (unsigned seed = 4400; seed < 4432; ++seed) {
        std::mt19937 random(seed);
        Dag dag;
        for (TaskId i = 0; i < 18; ++i) {
            const double work = 8 * (1 + random() % 4);
            dag.add_task(work, 1u << (random() % 4));
            for (TaskId j = 0; j < i; ++j) {
                if (random() % 4 == 0) {
                    dag.add_dependency(j, i, random() % 7);
                }
            }
        }
        const auto full = FullTcaHeftScheduler{}.schedule(dag, ps, net, costs);
        const auto simple = TopologyNoQueueScheduler{}.schedule(dag, ps, net, costs);
        const auto heft = HeftScheduler{}.schedule(dag, ps, costs);
        check(full.scheduling_order == heft.scheduling_order &&
                  simple.scheduling_order == heft.scheduling_order, "identical HEFT order");
        checked += verify(dag, ps, net, full, true);
        checked += verify(dag, ps, net, simple, false);
    }
    std::cout << "Seeds 4400-4431, checked processor trials: " << checked << '\n';
    return 0;
} catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
}
