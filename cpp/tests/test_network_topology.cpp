#include "hcds/network_topology.h"
#include "test_support.h"

using namespace hcds;
using namespace test;

namespace {

void verify(const NetworkTopology& net, double bytes, const std::vector<NetworkNodeId>& nodes,
            const std::vector<LinkId>& links, double seconds) {
    const auto route = net.find_route(nodes.front(), nodes.back(), bytes);
    check(route && route->nodes == nodes && route->links == links, "unexpected path");
    check(nodes.size() == links.size() + 1, "path length");
    for (std::size_t i = 0; i < links.size(); ++i) {
        const auto& edge = net.get_link(links[i]);
        check(edge.id == links[i] && edge.from == nodes[i] && edge.to == nodes[i + 1],
              "discontinuous path");
    }
    check(std::abs(route->estimated_time_s - seconds) < 1e-12, "incorrect service time");
}

void directed_links() {
    NetworkTopology net;
    check(net.add_node("a") == 0 && net.add_node("b") == 1, "node ID");
    check(net.get_node(1).label == "b" && !net.has_node(2), "node query");
    check(net.add_link(0, 1, 100, 0.5) == 0, "link ID");
    verify(net, 100, {0, 1}, {0}, 1.5);
    verify(net, 100, {1}, {}, 0);
    check(!net.find_route(1, 0, 100), "implicit reverse link");
    net.add_link(0, 1, 200, 0);
    net.add_link(0, 1, 200, 0);
    verify(net, 100, {0, 1}, {1}, 0.5);
    check(net.link_count() == 3 && net.has_link(2) && !net.has_link(3), "link query");
}

void message_size() {
    NetworkTopology net;
    for (const auto name : {"host_a", "low_latency", "high_bandwidth", "host_b"}) {
        net.add_node(name);
    }
    net.add_link(0, 1, 1000000, 0.001);
    net.add_link(1, 3, 1000000, 0.001);
    net.add_link(0, 2, 100000000, 0.01);
    net.add_link(2, 3, 100000000, 0.01);
    net.add_link(1, 0, 1000000, 0.001);
    net.add_link(3, 1, 1000000, 0.001);
    net.add_link(2, 0, 100000000, 0.01);
    net.add_link(3, 2, 100000000, 0.01);
    verify(net, 1024, {0, 1, 3}, {0, 1}, 0.004048);
    verify(net, 104857600, {0, 2, 3}, {2, 3}, 2.117152);
    verify(net, 1024, {3, 1, 0}, {5, 4}, 0.004048);
    for (double bytes : {1024.0, 104857600.0}) {
        const auto path = net.find_route(0, 3, bytes).value();
        std::cout.precision(12);
        std::cout << bytes << " bytes via node " << path.nodes[1]
                  << " in " << path.estimated_time_s << " s\n";
    }
}

void parallel_hops() {
    NetworkTopology net;
    net.add_node("source");
    net.add_node("relay");
    net.add_node("destination");
    net.add_link(0, 1, 1, 0);
    net.add_link(0, 1, 4, 0);
    net.add_link(1, 2, 1, 1);
    net.add_link(1, 2, 1, 0);
    // 到达终点前会弹出中继节点的过期记录。两跳都应保留更快的链路 ID。
    verify(net, 4, {0, 1, 2}, {1, 3}, 5);
}

void equal_cost() {
    NetworkTopology net;
    for (const auto name : {"a", "b", "c", "d"}) {
        net.add_node(name);
    }
    net.add_link(0, 2, 1, 0);
    net.add_link(0, 1, 1, 0);
    net.add_link(2, 3, 1, 0);
    net.add_link(1, 3, 1, 0);
    net.add_link(0, 3, 1, 2);
    for (int i = 0; i < 10; ++i) {
        verify(net, 1, {0, 1, 3}, {1, 3}, 2);
    }
}

void invalid_inputs() {
    NetworkTopology net;
    net.add_node("a");
    net.add_node("b");
    rejects<std::out_of_range>([&] { net.find_route(2, 0, 1); }, "source");
    rejects<std::out_of_range>([&] { net.find_route(0, 2, 1); }, "destination");
    rejects<std::out_of_range>([&] { net.add_link(0, 2, 1, 0); }, "endpoint");
    rejects<std::out_of_range>([&] { net.get_node(2); }, "node");
    rejects<std::out_of_range>([&] { net.get_link(0); }, "link");
    rejects<std::invalid_argument>([&] { net.add_node(""); }, "label");
    rejects<std::invalid_argument>([&] { net.add_link(0, 0, 1, 0); }, "self loop");
    rejects<std::invalid_argument>([&] { net.find_route(0, 0, 0); }, "zero bytes");
    rejects<std::invalid_argument>([&] { net.add_link(0, 1, 0, 0); }, "zero bandwidth");
    for (double bad : invalid_nonnegative) {
        rejects<std::invalid_argument>([&] { net.add_link(0, 1, bad, 0); }, "bandwidth");
        rejects<std::invalid_argument>([&] { net.add_link(0, 1, 1, bad); }, "latency");
        rejects<std::invalid_argument>([&] { net.find_route(0, 1, bad); }, "bytes");
    }
    check(net.node_count() == 2 && net.link_count() == 0, "invalid input saved");
    net.add_node("c");
    net.add_link(0, 1, 1, 0);
    net.add_link(1, 2, 1, 0);
    const double huge = std::numeric_limits<double>::max();
    rejects<std::overflow_error>([&] { net.find_route(0, 2, huge); }, "path overflow");
    net.add_link(2, 0, 0.5, 0);
    rejects<std::overflow_error>([&] { net.find_route(2, 0, huge); }, "link overflow");
}

}  // namespace

int main() try {
    directed_links();
    message_size();
    parallel_hops();
    equal_cost();
    invalid_inputs();
} catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
}
