#pragma once

#include <cstddef>
#include <optional>
#include <string>
#include <vector>

namespace hcds {

using NetworkNodeId = std::size_t;
using LinkId = std::size_t;

struct NetworkNode {
    NetworkNodeId id;
    std::string label;
};

struct NetworkLink {
    LinkId id;
    NetworkNodeId from;
    NetworkNodeId to;
    double bandwidth_bytes_per_s;
    double latency_s;

    double service_time_s(double data_size_bytes) const;
};

struct Route {
    std::vector<NetworkNodeId> nodes;
    std::vector<LinkId> links;
    double estimated_time_s;
};

class NetworkTopology {
public:
    NetworkNodeId add_node(const std::string& label);
    LinkId add_link(NetworkNodeId from, NetworkNodeId to,
                    double bandwidth_bytes_per_s, double latency_s);

    const NetworkNode& get_node(NetworkNodeId id) const { return nodes_.at(id); }
    const NetworkLink& get_link(LinkId id) const { return links_.at(id); }
    bool has_node(NetworkNodeId id) const { return id < nodes_.size(); }
    bool has_link(LinkId id) const { return id < links_.size(); }
    std::size_t node_count() const { return nodes_.size(); }
    std::size_t link_count() const { return links_.size(); }

    // 只查询正数据量的静态路径。合法但不可达时返回 nullopt。
    std::optional<Route> find_route(NetworkNodeId source, NetworkNodeId destination,
                                    double data_size_bytes) const;

private:
    std::vector<NetworkNode> nodes_;
    std::vector<NetworkLink> links_;
    std::vector<std::vector<LinkId>> outgoing_;
};

}  // namespace hcds
