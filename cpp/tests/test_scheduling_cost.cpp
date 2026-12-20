#include "hcds/scheduling_cost.h"
#include "test_support.h"

#include <cmath>
#include <exception>
#include <iostream>
#include <limits>
#include <stdexcept>

using namespace hcds;
using namespace test;

namespace {

void static_communication_parameters() {
    // 六个方向的带宽均值为 20 bytes/s，三个发送端启动时间均值为 0.5 s。
    const StaticCommunicationCosts costs(
        {{0, 10, 20}, {30, 0, 10}, {20, 30, 0}}, {0.25, 0.5, 0.75});
    check(costs.processor_count() == 3, "matrix dimension");
    check(costs.average_cost(120) == 6.5, "average rates before dividing");
    check(costs.average_cost(0) == 0, "zero-byte rank cost");
    check(costs.cost(0, 1, 120) == 12.25, "forward rate and sender startup");
    check(costs.cost(1, 0, 120) == 4.5, "reverse rate and sender startup");
    check(costs.cost(2, 2, 120) == 0, "local dependency");
    check(costs.cost(1, 2, 0) == 0, "zero-byte remote dependency");
    rejects<std::out_of_range>([&] { costs.cost(3, 3, 0); }, "invalid local ID");
    rejects<std::out_of_range>([&] { costs.cost(0, 3, 0); }, "invalid destination ID");
    rejects<std::invalid_argument>([&] { costs.cost(0, 0, -1); }, "invalid local payload");

    const StaticCommunicationCosts single({{0}}, {0.5});
    check(single.average_cost(120) == 0 && single.cost(0, 0, 120) == 0,
          "one processor only has local dependencies");
    rejects<std::invalid_argument>([&] { single.average_cost(inf); }, "invalid single payload");

    const double max = std::numeric_limits<double>::max();
    const StaticCommunicationCosts extreme({{0, max}, {max, 0}}, {max, max});
    check(extreme.average_cost(1) == max, "finite startup mean without summing");
    const StaticCommunicationCosts fast({{0, max}, {max, 0}}, {0, 0});
    check(fast.average_cost(max) == 1, "finite bandwidth mean without summing");

    rejects<std::invalid_argument>([] { StaticCommunicationCosts({}, {}); }, "empty domain");
    rejects<std::invalid_argument>(
        [] { StaticCommunicationCosts({{0, 1}, {1}}, {0, 0}); }, "ragged matrix");
    rejects<std::invalid_argument>(
        [] { StaticCommunicationCosts({{0, 1}, {1, 0}}, {0}); }, "missing sender startup");
    rejects<std::invalid_argument>(
        [] { StaticCommunicationCosts({{0, 1}, {0, 0}}, {0, 0}); }, "zero reverse rate");
    for (double bad : invalid_nonnegative) {
        rejects<std::invalid_argument>(
            [bad] { StaticCommunicationCosts({{0, bad}, {1, 0}}, {0, 0}); }, "invalid rate");
        rejects<std::invalid_argument>(
            [bad] { StaticCommunicationCosts({{0, 1}, {1, 0}}, {0, bad}); }, "invalid startup");
    }
}

}  // namespace

int main() try {
    ProcessorSet processors;
    const Task task{0, 120, 100};
    rejects<std::domain_error>([&] { average_computation_cost(task, processors); },
                               "empty processor set");

    processors.add_processor(10, 200, 0);
    processors.add_processor(30, 50, 1);
    processors.add_processor(20, 150, 2);
    const double mean = average_computation_cost(task, processors);
    check(mean == 9.0, "skip the infeasible processor between two feasible ones");
    check(std::abs(average_computation_cost({1, 120, 50}, processors) - 22.0 / 3.0) < 1e-12,
          "average the three execution times");
    check(average_computation_cost({2, 120, 200}, processors) == 12.0, "exact capacity");
    check(average_computation_cost({3, 0, 100}, processors) == 0.0, "zero workload");
    rejects<std::domain_error>([&] { average_computation_cost({4, 120, 201}, processors); },
                               "insufficient memory everywhere");

    ProcessorSet large;
    large.add_processor(1, 100, 0);
    large.add_processor(1, 100, 1);
    const Task huge{5, std::numeric_limits<double>::max(), 100};
    check(average_computation_cost(huge, large) == huge.workload_mi,
          "finite mean even when the sum would overflow");
    large.add_processor(0.5, 100, 2);
    rejects<std::overflow_error>([&] { average_computation_cost(huge, large); },
                                 "individual execution time overflow");
    std::cout << "Average computation cost: " << mean << " s\n";

    const double comm = average_communication_cost(100.0, 50.0, 0.5);
    check(comm == 2.5, "startup plus transfer time");
    check(average_communication_cost(120'000'000, 20'000'000, 0.5) == 6.5,
          "120 MB at 20 MB/s plus startup");
    check(average_communication_cost(0.0, 50.0, 0.5) == 0.0,
          "zero bytes ignore startup time");
    // 零字节只免去通信成本，仍须检查通信参数。
    rejects<std::invalid_argument>(
        [] { average_communication_cost(0.0, 0.0, 0.5); }, "zero bytes with zero bandwidth");
    rejects<std::invalid_argument>(
        [] { average_communication_cost(0.0, 50.0, inf); }, "zero bytes with infinite startup");
    // 正数据量除以极大带宽可能下溢到 0，启动时间仍须计入。
    const double smallest = std::numeric_limits<double>::min();
    const double largest = std::numeric_limits<double>::max();
    check(average_communication_cost(smallest, largest, 0.5) == 0.5,
          "positive payload retains startup after transfer underflow");
    check(average_communication_cost(largest, 1.0, 0.0) == largest,
          "largest finite transfer time is valid");
    check(average_communication_cost(100.0, 50.0, 0.0) == 2.0, "zero startup");
    for (double bad : invalid_nonnegative) {
        rejects<std::invalid_argument>(
            [&] { average_communication_cost(bad, 50.0, 0.5); }, "data size");
        rejects<std::invalid_argument>(
            [&] { average_communication_cost(100.0, 50.0, bad); }, "startup");
        rejects<std::invalid_argument>(
            [&] { average_communication_cost(100.0, bad, 0.5); }, "bandwidth");
    }
    rejects<std::invalid_argument>(
        [&] { average_communication_cost(100.0, 0.0, 0.5); }, "zero bandwidth");
    rejects<std::overflow_error>(
        [&] {
            average_communication_cost(std::numeric_limits<double>::max(), 0.5, 0.0);
        },
        "transfer overflow");
    rejects<std::overflow_error>(
        [&] {
            average_communication_cost(std::numeric_limits<double>::max(), 1.0,
                                       std::numeric_limits<double>::max());
        },
        "startup sum overflow");
    std::cout << "Average communication cost: " << comm << " s\n";
    static_communication_parameters();
} catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
}
