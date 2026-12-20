#include "hcds/scheduling_cost.h"
#include "test_support.h"

#include <cmath>
#include <exception>
#include <iostream>
#include <limits>
#include <stdexcept>

using namespace hcds;
using namespace test;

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
} catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
}
