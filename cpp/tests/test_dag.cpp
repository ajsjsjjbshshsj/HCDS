#include "hcds/dag.h"

#include <iostream>
#include <limits>
#include <stdexcept>
#include <vector>

namespace {

using hcds::Dag;
using hcds::TaskId;

// Release 下 assert 可能被禁用，测试检查始终执行。
void check(bool condition, const char* message) {
    if (!condition) {
        throw std::runtime_error(message);
    }
}

template <typename Exception, typename Action>
void expect_throw(Action action) {
    try {
        action();
    } catch (const Exception&) {
        return;
    }
    throw std::runtime_error("expected exception was not thrown");
}

Dag make_graph(std::size_t count) {
    Dag graph;
    for (TaskId i = 0; i < count; ++i) {
        check(graph.add_task(10, 20) == i, "non-contiguous task ID");
    }
    return graph;
}

void verify_order(const Dag& graph) {
    const auto n = graph.tasks().size();
    const auto order = graph.topological_order();
    check(graph.is_acyclic(), "unexpected cycle");
    check(order.size() == n && graph.adjacency().size() == n, "wrong vertex count");

    // n 作为未出现标记。每条边只需两次下标访问即可验证先后关系。
    std::vector<std::size_t> position(n, n);
    for (std::size_t i = 0; i < n; ++i) {
        const auto id = order[i];
        check(id < n && position[id] == n, "invalid or repeated ID");
        position[id] = i;
    }
    for (TaskId from = 0; from < n; ++from) {
        for (const auto& edge : graph.adjacency()[from]) {
            check(edge.to < n && position[from] < position[edge.to], "dependency violated");
        }
    }
}

void single_task() {
    const auto graph = make_graph(1);
    const auto& task = graph.tasks().at(0);
    check(task.id == 0 && task.workload_mi == 10 && task.memory_demand_mb == 20,
          "incorrect task fields");
    verify_order(graph);
}

void chain() {
    auto graph = make_graph(3);
    graph.add_dependency(2, 0, 128);
    graph.add_dependency(0, 1, 64);
    const auto& edge = graph.adjacency().at(2).at(0);
    check(edge.to == 0 && edge.data_size_bytes == 128, "incorrect edge fields");
    verify_order(graph);
}

void diamond() {
    auto graph = make_graph(4);
    graph.add_dependency(0, 1, 10);
    graph.add_dependency(0, 2, 20);
    graph.add_dependency(1, 3, 30);
    graph.add_dependency(2, 3, 40);
    check(graph.adjacency().at(0).size() == 2, "missing branch");
    verify_order(graph);
    verify_order(graph);  // 排序不能破坏原图。
}

void reverse_ids_join() {
    // 0 的编号最小，仍然必须等待短支路和长支路都结束。
    auto graph = make_graph(4);
    graph.add_dependency(3, 0, 10);
    graph.add_dependency(3, 2, 20);
    graph.add_dependency(2, 1, 30);
    graph.add_dependency(1, 0, 40);
    verify_order(graph);
}

void invalid_ids() {
    auto graph = make_graph(2);
    expect_throw<std::out_of_range>([&] { graph.add_dependency(2, 0, 1); });
    expect_throw<std::out_of_range>([&] { graph.add_dependency(0, 2, 1); });
    verify_order(graph);
}

void self_loop() {
    auto graph = make_graph(1);
    expect_throw<std::invalid_argument>([&] { graph.add_dependency(0, 0, 1); });
    verify_order(graph);
}

void duplicate() {
    auto graph = make_graph(2);
    graph.add_dependency(0, 1, 1);
    expect_throw<std::invalid_argument>([&] { graph.add_dependency(0, 1, 2); });
    const auto& edges = graph.adjacency().at(0);
    check(edges.size() == 1 && edges[0].data_size_bytes == 1, "original edge changed");
    verify_order(graph);
}

void cycle() {
    // 先成功输出一个顶点后才卡住，必须拒绝部分结果。
    auto graph = make_graph(3);
    graph.add_dependency(0, 1, 1);
    graph.add_dependency(1, 2, 1);
    graph.add_dependency(2, 1, 1);
    check(!graph.is_acyclic(), "missed cycle");
    expect_throw<std::runtime_error>([&] { graph.topological_order(); });
}

void invalid_numbers() {
    auto graph = make_graph(2);
    const auto inf = std::numeric_limits<double>::infinity();
    for (double value : {-1.0, inf, -inf, std::numeric_limits<double>::quiet_NaN()}) {
        expect_throw<std::invalid_argument>([&] { graph.add_task(value, 0); });
        expect_throw<std::invalid_argument>([&] { graph.add_task(0, value); });
        expect_throw<std::invalid_argument>([&] { graph.add_dependency(0, 1, value); });
    }
    check(graph.tasks().size() == 2 && graph.adjacency().at(0).empty(), "invalid input saved");
    verify_order(graph);
}

void zero_cost() {
    Dag graph;
    const auto a = graph.add_task(0, 0);
    const auto b = graph.add_task(0, 0);
    graph.add_dependency(b, a, 0);
    check(graph.adjacency().at(b).size() == 1, "lost zero-byte dependency");
    verify_order(graph);
}

}  // namespace

int main() {
    const struct {
        const char* name;
        void (*run)();
    } cases[] = {
        {"empty", [] { verify_order(Dag{}); }},
        {"single", single_task},
        {"chain", chain},
        {"diamond", diamond},
        {"join with reverse IDs", reverse_ids_join},
        {"isolated", [] { verify_order(make_graph(5)); }},
        {"invalid IDs", invalid_ids},
        {"self-loop", self_loop},
        {"duplicate", duplicate},
        {"cycle with prefix", cycle},
        {"invalid numbers", invalid_numbers},
        {"zero cost", zero_cost},
    };

    int failures = 0;
    for (const auto& test : cases) {
        try {
            test.run();
            std::cout << "[PASS] " << test.name << '\n';
        } catch (const std::exception& error) {
            std::cerr << "[FAIL] " << test.name << ": " << error.what() << '\n';
            ++failures;
        }
    }
    return failures == 0 ? 0 : 1;
}
