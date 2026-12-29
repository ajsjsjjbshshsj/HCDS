#include "hcds/task_rank.h"
#include "test_support.h"

#include <exception>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <vector>

using namespace hcds;
using namespace test;

int main() try {
    ProcessorSet processors;
    processors.add_processor(1, 100, 0);
    processors.add_processor(1, 50, 1);
    const StaticCommunicationCosts comm({{0, 1}, {1, 0}}, {0, 0});
    const auto rank = [&](const Dag& dag) {
        return compute_upward_ranks(dag, processors, comm);
    };
    check(rank(Dag{}).empty(), "empty DAG");

    Dag diamond;
    for (double work : {10, 20, 15, 8}) {
        diamond.add_task(work, 0);
    }
    diamond.add_dependency(0, 1, 2);
    diamond.add_dependency(0, 2, 4);
    diamond.add_dependency(1, 3, 3);
    diamond.add_dependency(2, 3, 5);
    const auto values = rank(diamond);
    check(values == std::vector<double>{43, 31, 28, 8}, "diamond upward ranks");
    std::cout << "Upward ranks:";
    for (double value : values) {
        std::cout << ' ' << value;
    }
    std::cout << '\n';

    // 任务 ID 与拓扑序不同，两个入口共享出口，另有孤立任务。
    Dag multi;
    for (double work : {8, 0, 2, 4}) {
        multi.add_task(work, 0);
    }
    multi.add_dependency(1, 0, 0);
    multi.add_dependency(2, 0, 3);
    check(rank(multi) == std::vector<double>{8, 8, 13, 4}, "zero cost and multiple roots");
    multi.add_dependency(0, 1, 0);
    rejects<std::runtime_error>([&] { rank(multi); }, "cycle");

    const StaticCommunicationCosts single({{0}}, {0});
    rejects<std::invalid_argument>(
        [&] { compute_upward_ranks(diamond, processors, single); }, "matrix size");
    Dag infeasible;
    infeasible.add_task(1, 101);
    rejects<std::domain_error>([&] { rank(infeasible); }, "no feasible processor");

    const double large = std::numeric_limits<double>::max();
    Dag overflow;
    overflow.add_task(0, 0);
    overflow.add_task(large, 0);
    overflow.add_dependency(0, 1, large);
    rejects<std::overflow_error>([&] { rank(overflow); }, "edge plus successor overflow");
    Dag chain;
    chain.add_task(large, 0);
    chain.add_task(large, 0);
    chain.add_dependency(0, 1, 0);
    rejects<std::overflow_error>([&] { rank(chain); }, "computation plus tail overflow");

    check(order_by_upward_ranks(Dag{}, {}).empty(), "empty rank order");
    const auto diamond_order = order_by_upward_ranks(diamond, values);
    check(diamond_order == std::vector<TaskId>{0, 1, 2, 3}, "diamond rank order");
    std::cout << "Upward rank order:";
    for (TaskId id : diamond_order) {
        std::cout << ' ' << id;
    }
    std::cout << '\n';

    // 任务 0 与 1 的秩同为 8。拓扑序是 1,2,3,0，稳定排序后 1 仍在 0 前。
    Dag tied;
    for (double work : {8, 0, 2, 4}) {
        tied.add_task(work, 0);
    }
    tied.add_dependency(1, 0, 0);
    tied.add_dependency(2, 0, 3);
    check(order_by_upward_ranks(tied, rank(tied)) == std::vector<TaskId>{2, 1, 0, 3},
          "equal ranks keep topological order");

    Dag zero_chain;
    for (int i = 0; i < 3; ++i) {
        zero_chain.add_task(0, 0);
    }
    zero_chain.add_dependency(2, 0, 0);
    zero_chain.add_dependency(0, 1, 0);
    check(order_by_upward_ranks(zero_chain, rank(zero_chain)) == std::vector<TaskId>{2, 0, 1},
          "all zero ranks preserve non-ID topological order");
    // 只有 2 -> 0 违反单调性，稳定排序本身无法修复这种输入。
    rejects<std::invalid_argument>(
        [&] { order_by_upward_ranks(zero_chain, {2, 1, 0}); }, "successor outranks predecessor");

    rejects<std::invalid_argument>(
        [&] { order_by_upward_ranks(diamond, {43, 31, 28}); }, "rank count");
    for (double bad : invalid_nonnegative) {
        rejects<std::invalid_argument>(
            [&] { order_by_upward_ranks(diamond, {43, bad, 28, 8}); }, "invalid rank");
    }
    Dag cyclic;
    cyclic.add_task(1, 0);
    cyclic.add_task(1, 0);
    cyclic.add_dependency(0, 1, 0);
    cyclic.add_dependency(1, 0, 0);
    rejects<std::runtime_error>(
        [&] { order_by_upward_ranks(cyclic, {1, 1}); }, "cycle");
} catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
}
