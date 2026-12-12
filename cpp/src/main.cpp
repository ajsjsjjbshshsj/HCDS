#include "hcds/dag.h"

#include <exception>
#include <iostream>

int main() {
    try {
        hcds::Dag graph;
        const auto a = graph.add_task(100, 64);
        const auto b = graph.add_task(200, 128);
        const auto c = graph.add_task(150, 128);
        const auto d = graph.add_task(80, 64);

        graph.add_dependency(a, b, 1000);
        graph.add_dependency(a, c, 2000);
        graph.add_dependency(b, d, 3000);
        graph.add_dependency(c, d, 4000);

        const auto order = graph.topological_order();
        std::cout << "Topological order:";
        for (const auto id : order) {
            std::cout << ' ' << id;
        }
        std::cout << '\n';
    } catch (const std::exception& error) {
        std::cerr << "hcds: " << error.what() << '\n';
        return 1;
    }
    return 0;
}
