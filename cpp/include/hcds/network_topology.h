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
    LinkId id;//链路ID
    NetworkNodeId from;//起始节点ID
    NetworkNodeId to;//终止节点ID
    double bandwidth_bytes_per_s;//带宽，单位：B/s
    double latency_s;//延迟，单位：s

    double service_time_s(double data_size_bytes) const;//服务时间，单位：s
};

struct Route {
    std::vector<NetworkNodeId> nodes;//节点列表
    std::vector<LinkId> links;//链路列表
    double estimated_time_s;//估计时间，单位：s
};

class NetworkTopology {
public:
    NetworkNodeId add_node(const std::string& label);
    LinkId add_link(NetworkNodeId from, NetworkNodeId to,
                    double bandwidth_bytes_per_s, double latency_s);

    const NetworkNode& get_node(NetworkNodeId id) const { return nodes_.at(id); }//获取节点
    const NetworkLink& get_link(LinkId id) const { return links_.at(id); }//获取链路
    bool has_node(NetworkNodeId id) const { return id < nodes_.size(); }//是否存在节点
    bool has_link(LinkId id) const { return id < links_.size(); }
    std::size_t node_count() const { return nodes_.size(); }//节点数量
    std::size_t link_count() const { return links_.size(); }//链路数量

    // 只查询正数据量的静态路径。合法但不可达时返回 nullopt。
    std::optional<Route> find_route(NetworkNodeId source, NetworkNodeId destination,
                                    double data_size_bytes) const;

private:
    std::vector<NetworkNode> nodes_;
    std::vector<NetworkLink> links_;
    std::vector<std::vector<LinkId>> outgoing_;
};

}  // namespace hcds
