// Standalone cross-revision check. Built against both revisions by verify_step6_reference.py.
#include "hcds/joint_placement.h"
#include "hcds/simulator.h"
#include "hcds/sp_tca_heft_scheduler.h"
#include "step6_cases.h"

#include <iomanip>
#include <iostream>
#include <string>

namespace {
using namespace hcds;

template<class T>
void sequence(const std::vector<T>& v) {
    std::cout << ' ' << v.size();
    for (const auto& x : v) std::cout << ' ' << x;
}

void transfers(const std::vector<TransferRecord>& rows) {
    std::cout << ' ' << rows.size();
    for (const auto& t : rows) {
        std::cout << ' ' << t.source_task_id << ' ' << t.destination_task_id << ' '
                  << t.dependency_order << ' ' << t.data_size_bytes;
        sequence(t.route_nodes);
        sequence(t.route_links);
        std::cout << ' ' << t.hops.size();
        for (const auto& h : t.hops) {
            std::cout << ' ' << h.link_id << ' ' << h.start_time_s << ' ' << h.finish_time_s
                      << ' ' << h.waiting_time_s << ' ' << h.request_round.has_value()
                      << ' ' << h.request_round.value_or(0);
        }
    }
}

void record(const step6::Case& c, const char* method, const TcaHeftResult& s) {
    const auto replay = Simulator{}.run(c.dag, c.ps, c.net, s.plan);
    std::cout << c.name << ',' << method << ',' << s.predicted_makespan;
    sequence(s.plan.processor_for_task);
    for (const auto& row : s.plan.execution_order) sequence(row);
    sequence(s.upward_ranks);
    sequence(s.scheduling_order);
    sequence(s.data_ready_times);
    sequence(s.start_times);
    sequence(s.finish_times);
    for (const auto& row : s.trials) {
        std::cout << ' ' << row.size();
        for (const auto& t : row) {
            std::cout << ' ' << t.processor_id << ' ' << t.data_ready_time_s << ' '
                      << t.start_time_s << ' ' << t.finish_time_s;
        }
    }
    transfers(s.reservations);
    for (const auto& t : replay.tasks) {
        std::cout << ' ' << t.task_id << ' ' << t.processor_id << ' ' << int(t.state)
                  << ' ' << t.execution_time_s << ' ' << t.ready_time_s
                  << ' ' << t.start_time_s << ' ' << t.finish_time_s;
    }
    transfers(replay.transfers);
    std::cout << ' ' << replay.makespan_s << ' ' << replay.total_computation_time_s
              << ' ' << replay.total_communication_service_time_s << ' ' << replay.total_link_wait_time_s << '\n';
}

void compare(const step6::Input& input) {
    const auto& c = input.c;
    const auto costs = c.costs();
    record(c, "full", FullTcaHeftScheduler{}.schedule(c.dag, c.ps, c.net, costs));
    record(c, "no_queue", TopologyNoQueueScheduler{}.schedule(c.dag, c.ps, c.net, costs));
    record(c, "slot", SpTcaHeftScheduler{}.schedule(c.dag, c.ps, c.net, costs).schedule);
    using Rule = PlacementRule;
    auto rule = [&](const char* name, Rule value) {
        record(c, name, JointPlacementScheduler{}.schedule(c.dag, c.ps, c.net, costs, value).schedule);
    };
    rule("joint", Rule::Joint);
    rule("x_only", Rule::XOnly);
    rule("j_only", Rule::JoinOnly);
    rule("planned", Rule::PlannedOrder);
    rule("no_slots", Rule::IgnoreSlots);
}

// Build this same serializer against the pre-Step-8 tree and the current core.
// Exercise the old default APIs without depending on any new output switches.
void compare_pruning(const step6::Input& input) {
    const auto& c = input.c;
    const auto costs = c.costs();
    record(c, "full", FullTcaHeftScheduler{}.schedule(c.dag, c.ps, c.net, costs));
    auto level = [&](const char* name, PruningLevel value) {
        record(c, name, SpTcaHeftScheduler{}.schedule(c.dag, c.ps, c.net, costs, value).schedule);
    };
    level("ordered", PruningLevel::Ordered);
    level("lower", PruningLevel::NoQueue);
    level("capacity", PruningLevel::Capacity);
    level("slot", PruningLevel::SlotDeadline);
}
}  // namespace

int main(int argc, char** argv) {
    std::ios::sync_with_stdio(false);
    std::cout << std::setprecision(17);
    if (argc == 2 && std::string(argv[1]) == "--step82") {
        for (unsigned seed : {6100u, 6101u}) step6::for_seed(seed, compare_pruning);
        return 0;
    }
    if (argc != 1) return 2;
    for (unsigned seed = 0; seed < 10; ++seed) step6::for_seed(seed, compare);
}
