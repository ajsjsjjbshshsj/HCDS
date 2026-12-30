#pragma once

#include "hcds/network_topology.h"

#include <map>
#include <optional>
#include <tuple>

namespace hcds::detail {

// 生命周期严格限定在一次规划，同一拓扑下才可复用。仅存路径和不可达结果，
// 不缓存到达时刻或预约。按值返回，候选移走路径时不会改变后续查询。
class PlanningRoutes {
public:
    PlanningRoutes(const NetworkTopology& net, bool enabled) : topology(net) {
        if (enabled) cache_.emplace();
    }

    std::optional<Route> find(NetworkNodeId source, NetworkNodeId target, double bytes) {
        if (!cache_) return topology.find_route(source, target, bytes);
        const Key key{source, target, bytes};
        const auto found = cache_->find(key);
        if (found != cache_->end()) return found->second;
        auto route = topology.find_route(source, target, bytes);
        cache_->emplace(key, route);
        return route;
    }

    const NetworkTopology& topology;

private:
    using Key = std::tuple<NetworkNodeId, NetworkNodeId, double>;
    std::optional<std::map<Key, std::optional<Route>>> cache_;
};

}  // namespace hcds::detail
