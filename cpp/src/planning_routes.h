#pragma once

#include "hcds/tca_heft_scheduler.h"

#include <chrono>
#include <map>
#include <optional>
#include <tuple>

namespace hcds::detail {

// 生命周期严格限定在一次规划，同一拓扑下才可复用。仅存路径和不可达结果，
// 不缓存到达时刻或预约。按值返回，候选移走路径时不会改变后续查询。
class PlanningRoutes {
public:
    PlanningRoutes(const NetworkTopology& net, bool enabled, PlanningWork* stats = nullptr)
        : topology(net), work(stats) {
        if (work) *work = {};
        if (enabled) build([&] { cache_.emplace(); });
    }

    std::optional<Route> find(NetworkNodeId source, NetworkNodeId target, double bytes) {
        if (work) ++work->queries;
        if (!cache_) {
            if (work) ++work->searches;
            return topology.find_route(source, target, bytes);
        }
        const Key key{source, target, bytes};
        const auto found = cache_->find(key);
        if (found != cache_->end()) {
            if (work) ++work->hits;
            return found->second;
        }
        if (work) ++work->searches;
        auto route = topology.find_route(source, target, bytes);
        build([&] { cache_->emplace(key, route); });
        if (work) ++work->entries;
        return route;
    }

    const NetworkTopology& topology;
    PlanningWork* const work;

private:
    template<class Operation>
    void build(Operation op) {
        if (!work) return op();
        using namespace std::chrono;
        const auto start = steady_clock::now();
        op();
        work->cache_build_ns += duration_cast<nanoseconds>(steady_clock::now() - start).count();
    }

    using Key = std::tuple<NetworkNodeId, NetworkNodeId, double>;
    std::optional<std::map<Key, std::optional<Route>>> cache_;
};

}  // namespace hcds::detail
