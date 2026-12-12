#include "hcds/processor_set.h"
#include "test_support.h"

using namespace hcds;
using namespace test;

int main() try {
    ProcessorSet set;
    NetworkTopology net;
    validate_processor_network_mapping(set, net);
    check(set.add_processor(10000, 2048, 0) == 0, "first ID");
    check(set.add_processor(7000, 0, 0) == 1, "second ID");
    check(set.size() == 2 && set.contains(1) && !set.contains(2), "membership");
    const auto& p = set.get_processor(1);
    check(p.id == 1 && p.compute_speed_mi_per_s == 7000 && p.memory_capacity_mb == 0 &&
          p.network_node_id == 0, "processor fields");
    rejects<std::out_of_range>([&] { set.get_processor(2); }, "invalid ID");
    rejects<std::out_of_range>([&] { set.is_memory_feasible(2, 0); }, "invalid memory check ID");
    rejects<std::invalid_argument>([&] { set.add_processor(0, 1, 0); }, "zero speed");
    for (double bad : invalid_nonnegative) {
        rejects<std::invalid_argument>([&] { set.add_processor(bad, 1, 0); }, "speed");
        rejects<std::invalid_argument>([&] { set.add_processor(1, bad, 0); }, "capacity");
        rejects<std::invalid_argument>([&] { set.is_memory_feasible(0, bad); }, "demand");
        rejects<std::invalid_argument>([&] { set.execution_time({0, bad, 0}, 0); }, "workload");
    }

    const Task task{0, 12000, 2048};
    check(set.is_memory_feasible(0, 2048) && !set.is_memory_feasible(0, 2049), "capacity");
    check(std::abs(set.execution_time(task, 0) - 1.2) < 1e-12, "seconds");
    check(set.execution_time({1, 0, 0}, 1) == 0, "zero work");
    rejects<std::domain_error>([&] { set.execution_time(task, 1); }, "infeasible time");

    const auto mapping = [&] { validate_processor_network_mapping(set, net); };
    rejects<std::out_of_range>(mapping, "empty network");
    net.add_node("shared");
    validate_processor_network_mapping(ProcessorSet{}, net);
    mapping();
    set.add_processor(0.5, 10, 1);
    rejects<std::out_of_range>(mapping, "missing endpoint");
    net.add_node("other");
    mapping();
    rejects<std::overflow_error>([&] {
        set.execution_time({0, std::numeric_limits<double>::max(), 0}, 2);
    }, "execution overflow");
    std::cout << "12000 MI / 10000 MI/s = 1.2 s\n";
} catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
}
