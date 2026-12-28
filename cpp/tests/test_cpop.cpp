#include "hcds/cpop_scheduler.h"
#include "hcds/fcfs_scheduler.h"
#include "hcds/heft_scheduler.h"
#include "hcds/simulator.h"
#include "test_support.h"

using namespace hcds;
using namespace test;

namespace {

void check_ranks(const std::vector<double>& values, const std::vector<double>& expected) {
    check(values.size() == expected.size(), "rank vector size");
    for (std::size_t i = 0; i < values.size(); ++i) {
        check(std::abs(values[i] - expected[i]) < 1e-10, "paper rank or priority");
    }
}

// Topcuoglu, Hariri & Wu (2002), Fig. 3, Table 1 and Fig. 4(b).
// Paper identifiers start at 1. One byte here costs one unit between processors.
void paper_example() {
    const std::vector<std::vector<double>> costs{
        {14, 16, 9}, {13, 19, 18}, {11, 13, 19}, {13, 8, 17}, {12, 13, 10},
        {13, 16, 9}, {7, 15, 11}, {5, 11, 14}, {18, 12, 20}, {21, 7, 16}};
    Dag dag;
    for (std::size_t i = 0; i < costs.size(); ++i) {
        dag.add_task(0, 0);
    }
    const auto edge = [&](TaskId from, TaskId to, double size) {
        dag.add_dependency(from - 1, to - 1, size);
    };
    edge(1, 2, 18);
    edge(1, 3, 12);
    edge(1, 4, 9);
    edge(1, 5, 11);
    edge(1, 6, 14);
    edge(2, 8, 19);
    edge(2, 9, 16);
    edge(3, 7, 23);
    edge(4, 8, 27);
    edge(4, 9, 23);
    edge(5, 9, 13);
    edge(6, 8, 15);
    edge(7, 10, 17);
    edge(8, 10, 11);
    edge(9, 10, 13);
    const StaticCommunicationCosts comm({{0, 1, 1}, {1, 0, 1}, {1, 1, 0}}, {0, 0, 0});
    const auto result = CpopScheduler{}.schedule_with_costs(dag, costs, comm);

    check_ranks(result.upward_ranks, {108, 77, 80, 80, 69, 190./3, 128./3, 107./3,
                                      133./3, 44./3});
    check_ranks(result.downward_ranks, {0, 31, 25, 22, 24, 27, 187./3, 200./3,
                                        191./3, 280./3});
    check_ranks(result.priorities, {108, 108, 105, 102, 93, 271./3, 105, 307./3, 108, 108});
    check(result.critical_path == std::vector<TaskId>{0, 1, 8, 9}, "paper critical path");
    check(result.critical_processor == 1, "paper P2 minimizes total cost (66, 54, 63)");
    check(result.scheduling_order == std::vector<TaskId>{0, 1, 2, 6, 3, 4, 8, 5, 7, 9},
          "paper ready queue order");
    check(result.plan.processor_for_task == std::vector<ProcessorId>{1, 1, 0, 2, 1, 2, 0, 2, 1, 1},
          "paper mapping");
    check(result.plan.execution_order ==
              std::vector<std::vector<TaskId>>{{2, 6}, {0, 1, 4, 8, 9}, {3, 5, 7}},
          "paper slots");
    check(result.start_times == std::vector<double>{0, 16, 28, 25, 35, 42, 39, 54, 65, 79},
          "paper start times");
    check(result.finish_times == std::vector<double>{16, 35, 39, 42, 48, 51, 46, 68, 77, 86},
          "paper finish times");
    check(result.predicted_makespan == 86, "paper schedule length");
    std::cout << "CPOP Fig. 4(b) schedule length: " << result.predicted_makespan << '\n';
}

const StaticCommunicationCosts two({{0, 1}, {1, 0}}, {0, 0});

NetworkTopology pair_network() {
    NetworkTopology net;
    net.add_node("P0");
    net.add_node("P1");
    net.add_link(0, 1, 1, 0);
    net.add_link(1, 0, 1, 0);
    return net;
}

void tied_diamond() {
    ProcessorSet processors;
    processors.add_processor(1, 1, 0);
    processors.add_processor(1, 1, 1);
    for (const TaskId first : {1, 2}) {
        Dag dag;
        for (const double work : {2, 8, 8, 2}) {
            dag.add_task(work, 1);
        }
        dag.add_dependency(0, first, 1);
        dag.add_dependency(0, 3 - first, 1);
        dag.add_dependency(1, 3, 1);
        dag.add_dependency(2, 3, 1);
        const auto result = CpopScheduler{}.schedule(dag, processors, two);
        check(result.upward_ranks == std::vector<double>{14, 11, 11, 2}, "diamond upward");
        check(result.downward_ranks == std::vector<double>{0, 3, 3, 12}, "diamond downward");
        check(result.priorities == std::vector<double>{14, 14, 14, 14}, "diamond priorities");
        check(result.critical_path == std::vector<TaskId>{0, first, 3},
              "only the first maximum successor belongs to the chosen path");
        check(result.critical_processor == 0, "path total tie (12, 12) uses lower ID");
        check(result.scheduling_order == std::vector<TaskId>{0, 1, 2, 3},
              "ready ties use TaskId independently of path ties");
        check(result.plan.processor_for_task[first] == 0, "chosen branch stays pinned");
        if (first == 1) {
            check(result.plan.processor_for_task == std::vector<ProcessorId>{0, 0, 1, 0},
                  "unselected tied branch uses minimum EFT");
            check(result.start_times == std::vector<double>{0, 2, 3, 12},
                  "join waits for the last remote input");
        }
        const auto run = Simulator{}.run(dag, processors, pair_network(), result.plan);
        check(run.makespan_s == (first == 1 ? 14 : 20), "diamond replay");
    }
}

void shortcut_between_critical_tasks() {
    // Every vertex has priority 12. The shortcut skips ten units of work.
    Dag dag;
    dag.add_task(1, 0);
    dag.add_task(10, 0);
    dag.add_task(1, 0);
    dag.add_dependency(0, 2, 0);
    dag.add_dependency(0, 1, 0);
    dag.add_dependency(1, 2, 0);
    ProcessorSet processors;
    processors.add_processor(1, 1, 0);
    processors.add_processor(1, 1, 1);
    const auto result = CpopScheduler{}.schedule(dag, processors, two);
    check(result.priorities == std::vector<double>{12, 12, 12}, "shortcut priorities");
    check(result.critical_path == std::vector<TaskId>{0, 1, 2},
          "a tied successor reached by a shortcut must not skip critical work");

    // (0.1 + 0.2) + 0.3 can round above 0.1 + (0.2 + 0.3).
    // Such a difference in priority cannot make the shortcut a longest edge.
    const auto decimal = CpopScheduler{}.schedule_with_costs(
        dag, {{0.1, 0.1}, {0.2, 0.2}, {0.3, 0.3}}, two);
    check(decimal.critical_path == result.critical_path, "rounded priority on a shortcut");
}

void memory_and_controls() {
    // A fits on both processors. B forces the entire CPOP path onto slower P1.
    Dag dag;
    dag.add_task(8, 1);
    dag.add_task(2, 2);
    dag.add_dependency(0, 1, 1);
    ProcessorSet processors;
    processors.add_processor(4, 1, 0);
    processors.add_processor(1, 2, 1);
    const auto net = pair_network();
    const auto cpop = CpopScheduler{}.schedule(dag, processors, two);
    const auto heft = HeftScheduler{}.schedule(dag, processors, two);
    const auto fcfs = FcfsScheduler{}.schedule(dag, processors);
    check(cpop.upward_ranks == std::vector<double>{8, 2} &&
              cpop.upward_ranks == heft.upward_ranks, "same feasible means as HEFT");
    check(cpop.critical_processor == 1 &&
              cpop.plan.processor_for_task == std::vector<ProcessorId>{1, 1},
          "path-wide memory constraint");
    const auto replay = [&](const SimulationPlan& plan) {
        return Simulator{}.run(dag, processors, net, plan).makespan_s;
    };
    const double c = replay(cpop.plan);
    const double h = replay(heft.plan);
    const double f = replay(fcfs);
    const double online = StrictFcfsScheduler{}.run(dag, processors, net).makespan_s;
    check(c == 10 && h == 5 && f == 5 && online == 5, "memory chain controls");
    std::cout << "Memory chain CPOP / HEFT / FCFS / strict FCFS: "
              << c << " / " << h << " / " << f << " / " << online << " s\n";
}

void insertion_and_replay() {
    // T0 -> T1 and T2 -> T1, plus T3 -> T4. T4 reserves P0 at [13,15).
    // Both noncritical T2 and critical T1 can be inserted before that reservation.
    Dag dag;
    dag.add_task(2, 1);
    dag.add_task(3, 1);
    dag.add_task(1, 1);
    dag.add_task(12, 1);
    dag.add_task(2, 2);
    dag.add_dependency(0, 1, 20);
    dag.add_dependency(2, 1, 0);
    dag.add_dependency(3, 4, 1);
    ProcessorSet processors;
    processors.add_processor(1, 2, 0);
    processors.add_processor(1, 1, 1);
    const auto result = CpopScheduler{}.schedule(dag, processors, two);
    check(result.priorities == std::vector<double>{25, 25, 4, 15, 15}, "multi-root priorities");
    check(result.critical_path == std::vector<TaskId>{0, 1}, "virtual endpoints omitted");
    check(result.scheduling_order == std::vector<TaskId>{0, 3, 4, 2, 1},
          "high-priority join enters heap only after both inputs are planned");
    check(result.plan.execution_order == std::vector<std::vector<TaskId>>{{0, 2, 1, 4}, {3}},
          "both placements use insertion");
    check(result.start_times == std::vector<double>{0, 3, 2, 0, 13} &&
              result.predicted_makespan == 15, "last placement need not finish last");
    const auto run = Simulator{}.run(dag, processors, pair_network(), result.plan);
    check(run.tasks[1].start_time_s == 3 && run.tasks[4].start_time_s == 13 &&
              run.makespan_s == 15, "replay uses inserted slot order");
    NetworkTopology slower;
    slower.add_node("P0");
    slower.add_node("P1");
    slower.add_link(1, 0, 0.5, 0);
    check(Simulator{}.run(dag, processors, slower, result.plan).makespan_s == 16,
          "execution times follow the actual link");
}

void directed_eft_tie() {
    Dag dag;
    dag.add_task(10, 2);
    dag.add_task(12, 2);
    dag.add_task(5, 1);
    dag.add_dependency(0, 1, 0);
    dag.add_dependency(0, 2, 10);
    ProcessorSet processors;
    processors.add_processor(1, 1, 0);
    processors.add_processor(1, 2, 1);
    const StaticCommunicationCosts directed({{0, 9}, {1, 0}}, {0, 2});
    const auto result = CpopScheduler{}.schedule(dag, processors, directed);
    // Average cost 1 + 10/5 = 3. P1 -> P0 costs 2 + 10/1 = 12.
    check(result.priorities == std::vector<double>{22, 22, 18}, "average communication");
    check(result.plan.processor_for_task == std::vector<ProcessorId>{1, 1, 0} &&
              result.start_times[2] == 22 && result.finish_times[2] == 27,
          "directed transfer and local wait tie on EFT");
}

void equivalent_cost_models() {
    Dag dag;
    dag.add_task(6, 0);
    dag.add_task(8, 0);
    dag.add_task(4, 0);
    dag.add_task(2, 0);
    dag.add_dependency(0, 1, 2);
    dag.add_dependency(0, 2, 1);
    dag.add_dependency(1, 3, 4);
    dag.add_dependency(2, 3, 1);
    ProcessorSet processors;
    processors.add_processor(1, 1, 0);
    processors.add_processor(2, 1, 1);
    const auto model = CpopScheduler{}.schedule(dag, processors, two);
    const auto matrix = CpopScheduler{}.schedule_with_costs(
        dag, {{6, 3}, {8, 4}, {4, 2}, {2, 1}}, two);
    check(model.upward_ranks == matrix.upward_ranks &&
              model.downward_ranks == matrix.downward_ranks &&
              model.priorities == matrix.priorities &&
              model.critical_path == matrix.critical_path &&
              model.critical_processor == matrix.critical_processor &&
              model.scheduling_order == matrix.scheduling_order &&
              model.plan.processor_for_task == matrix.plan.processor_for_task &&
              model.plan.execution_order == matrix.plan.execution_order &&
              model.start_times == matrix.start_times && model.finish_times == matrix.finish_times &&
              model.predicted_makespan == matrix.predicted_makespan,
          "identical computation times produce identical CPOP plans");
}

void empty_and_zero_costs() {
    ProcessorSet processors;
    processors.add_processor(1, 1, 0);
    const StaticCommunicationCosts one({{0}}, {0});
    const CpopScheduler scheduler;
    Dag dag;
    const auto empty = scheduler.schedule(dag, processors, one);
    check(empty.critical_path.empty() && !empty.critical_processor &&
              empty.plan.execution_order == std::vector<std::vector<TaskId>>{{}} &&
              empty.scheduling_order.empty() && empty.predicted_makespan == 0, "empty DAG");
    dag.add_task(1, 0);
    const auto single = scheduler.schedule(dag, processors, one);
    check(single.critical_path == std::vector<TaskId>{0} && single.critical_processor == 0 &&
              single.downward_ranks[0] == 0 && single.predicted_makespan == 1, "singleton");
    dag.add_task(0, 0);
    dag.add_task(0, 0);
    dag.add_dependency(2, 1, 0);
    dag.add_dependency(1, 0, 0);
    const auto result = scheduler.schedule(dag, processors, one);
    check(result.critical_path == std::vector<TaskId>{2, 1, 0} &&
              result.plan.execution_order[0] == result.critical_path,
          "same-start zero tasks retain topological order");
    NetworkTopology net;
    net.add_node("P0");
    check(Simulator{}.run(dag, processors, net, result.plan).makespan_s == 1,
          "zero-work replay");
}

void invalid_inputs() {
    const CpopScheduler scheduler;
    ProcessorSet processors;
    processors.add_processor(1, 1, 0);
    const StaticCommunicationCosts one({{0}}, {0});
    Dag dag;
    dag.add_task(1, 2);
    rejects<std::domain_error>([&] { scheduler.schedule(dag, processors, one); },
                               "no memory-feasible processor");
    rejects<std::invalid_argument>([&] { scheduler.schedule(dag, processors, two); },
                                   "communication size mismatch");
    rejects<std::invalid_argument>([&] { scheduler.schedule_with_costs(dag, {}, one); },
                                   "missing cost row");
    rejects<std::invalid_argument>([&] { scheduler.schedule_with_costs(dag, {{1}}, two); },
                                   "missing cost column");
    for (const double bad : invalid_nonnegative) {
        rejects<std::invalid_argument>([&] { scheduler.schedule_with_costs(dag, {{bad}}, one); },
                                       "invalid computation cost");
    }
    Dag chain;
    chain.add_task(1, 1);
    chain.add_task(1, 1);
    chain.add_dependency(0, 1, 0);
    const double large = std::numeric_limits<double>::max();
    rejects<std::overflow_error>(
        [&] { scheduler.schedule_with_costs(chain, {{large}, {large}}, one); },
        "rank overflow");
    chain.add_dependency(1, 0, 0);
    rejects<std::runtime_error>([&] { scheduler.schedule(chain, processors, one); }, "cycle");
}

}  // namespace

int main() try {
    paper_example();
    tied_diamond();
    shortcut_between_critical_tasks();
    memory_and_controls();
    insertion_and_replay();
    directed_eft_tie();
    equivalent_cost_models();
    empty_and_zero_costs();
    invalid_inputs();
    return 0;
} catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
}
