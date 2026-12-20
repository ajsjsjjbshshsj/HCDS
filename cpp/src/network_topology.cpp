#include "hcds/network_topology.h"

#include <algorithm>
#include <cmath>
#include <functional>
#include <limits>
#include <queue>
#include <stdexcept>
#include <utility>

namespace hcds {

double NetworkLink::service_time_s(double bytes) const {
    if (!std::isfinite(bytes) || bytes < 0) {
        throw std::invalid_argument("data_size_bytes must be finite and nonnegative");
    }
    const double cost = latency_s + bytes / bandwidth_bytes_per_s;
    if (!std::isfinite(cost)) {
        throw std::overflow_error("link service time overflow");
    }
    return cost;
}

NetworkNodeId NetworkTopology::add_node(const std::string& label) {
    if (label.empty()) {
        throw std::invalid_argument("network label cannot be empty");
    }
    const auto id = node_count();
    nodes_.push_back({id, label});
    try {
        outgoing_.emplace_back();
    } catch (...) {
        nodes_.pop_back();
        throw;
    }
    return id;
}//添加节点成功

LinkId NetworkTopology::add_link(NetworkNodeId from, NetworkNodeId to,
                                 double bandwidth, double latency) {
    if (!has_node(from) || !has_node(to)) {
        throw std::out_of_range("unknown network link endpoint");
    }//未知网络链路端点
    if (from == to) {
        throw std::invalid_argument("network self-loop");//网络自环
    }
    if (!std::isfinite(bandwidth) || bandwidth <= 0) {
        throw std::invalid_argument("bandwidth_bytes_per_s must be finite and positive");
    }//带宽必须为有限且正数
    if (!std::isfinite(latency) || latency < 0) {
        throw std::invalid_argument("latency_s must be finite and nonnegative");
    }//延迟必须为有限且非负数
    const auto id = link_count();//链路ID
    links_.push_back({id, from, to, bandwidth, latency});
    try {
        outgoing_[from].push_back(id);
    } catch (...) {
        links_.pop_back();
        throw;
    }//添加链路失败
    return id;
}

std::optional<Route> NetworkTopology::find_route(NetworkNodeId source, NetworkNodeId destination,
                                                  double bytes) const {
    if (!has_node(source) || !has_node(destination)) {
        throw std::out_of_range("unknown route endpoint");
    }
    if (!std::isfinite(bytes) || bytes <= 0) {
        throw std::invalid_argument("data_size_bytes must be finite and positive");
    }
    if (source == destination) {
        return Route{{source}, {}, 0};//源节点和目标节点相同，返回0
    }

    // pair 按距离、节点 ID 排序。记录前驱链路才能区分同一对端点的平行边。
    using Entry = std::pair<double, NetworkNodeId>;
    std::priority_queue<Entry, std::vector<Entry>, std::greater<Entry>> pending;
    std::vector<double> distance(node_count(), std::numeric_limits<double>::infinity());//距离
    std::vector<LinkId> incoming(node_count(), link_count());//前驱链路
    distance[source] = 0;
    pending.emplace(0, source);//入队

    while (!pending.empty()) {
        const auto [elapsed, node] = pending.top();//取出队首元素
        pending.pop();
        if (elapsed != distance[node]) {//更短的路径已经取代了这条堆记录
            continue;  // 更短的路径已经取代了这条堆记录。
        }
        if (node == destination) {//找到目标节点
            Route route{{destination}, {}, elapsed};//构建路由
            while (route.nodes.back() != source) {
                const auto id = incoming[route.nodes.back()];
                route.links.push_back(id);
                route.nodes.push_back(links_[id].from);
            }
            std::reverse(route.nodes.begin(), route.nodes.end());
            std::reverse(route.links.begin(), route.links.end());
            return route;
        } //找到目标节点，构建路由并返回
        

        for (const auto id : outgoing_[node]) {
            const auto& link = links_[id];
            const double cost = link.service_time_s(bytes);
            const double candidate = elapsed + cost;
            if (!std::isfinite(candidate)) {
                throw std::overflow_error("route time overflow");
            }
            // 出边按 LinkId 递增，相等时保留最先发现的前驱。
            if (candidate < distance[link.to]) {
                distance[link.to] = candidate;
                incoming[link.to] = id;
                pending.emplace(candidate, link.to);
            }
        }
    }
    return std::nullopt;
}

}  // namespace hcds
