#pragma once

#include "hcds/dag.h"
#include "hcds/processor_set.h"
#include "pruning_time.h"

#include <algorithm>
#include <cfenv>
#include <cmath>
#include <cstdint>
#include <limits>
#include <vector>

namespace hcds::detail {

// 一次规划内 DAG、端点和拓扑固定。只证明跳过寻路不会遗漏不可达或
// 时间异常，不能凭本证书判败。证明和保守回退见 docs/step83_safety.md。
class RouteSafety {
public:
    RouteSafety(const Dag& dag, const ProcessorSet& processors, const NetworkTopology& net) {
        if (!binary64_nearest() || processors.size() == 0) return;
        const auto root = processors.get_processor(0).network_node_id;
        bool shared = true;
        for (ProcessorId p = 0; p < processors.size(); ++p) {
            const auto endpoint = processors.get_processor(p).network_node_id;
            if (!net.has_node(endpoint)) return;
            if (endpoint != root) shared = false;
        }

        double least_bytes = inf, most_bytes = 0;
        for (const auto& edges : dag.adjacency()) {
            for (const auto& edge : edges) {
                if (edge.data_size_bytes == 0) continue;
                least_bytes = std::min(least_bytes, edge.data_size_bytes);
                most_bytes = std::max(most_bytes, edge.data_size_bytes);
            }
        }
        if (shared || most_bytes == 0) {
            valid_ = true;  // 同端点为零跳，零字节依赖不查询路径。
            return;
        }

        const auto n = net.node_count();
        Graph forward(n), reverse(n);
        double slowest = inf, fastest = 0, min_latency = inf, max_latency = 0;
        for (LinkId i = 0; i < net.link_count(); ++i) {
            const auto& link = net.get_link(i);
            forward[link.from].push_back(link.to);
            reverse[link.to].push_back(link.from);
            slowest = std::min(slowest, link.bandwidth_bytes_per_s);
            fastest = std::max(fastest, link.bandwidth_bytes_per_s);
            min_latency = std::min(min_latency, link.latency_s);
            max_latency = std::max(max_latency, link.latency_s);
        }
        if (!reaches_all(forward, root, processors) || !reaches_all(reverse, root, processors)) {
            return;
        }

        // Dijkstra 还会松弛未被最终路径选中的边。按全图极值包络所有服务，
        // 先留出除法与加法余量，避免因假想的极端组合产生新的溢出。
        constexpr double margin = std::numeric_limits<double>::max() / 4;
        if (max_latency > margin || most_bytes > margin * std::min(1.0, slowest) ||
            least_bytes < std::numeric_limits<double>::min() * std::max(1.0, fastest)) return;
        min_service_ = min_latency + least_bytes / fastest;
        max_service_ = max_latency + most_bytes / slowest;
        nodes_ = n;
        max_indegree_ = ((std::uint64_t{1} << 52) - 2) / n;
        valid_ = std::isnormal(min_service_) && std::isfinite(max_service_);
    }

    bool certified(double prefix_finish, double duration, std::size_t indegree) const {
        if (!valid_ || !binary64_nearest() || !std::isfinite(prefix_finish) || prefix_finish < 0 ||
            !std::isnormal(duration) || duration <= 0) return false;

        // 前缀、每个输入至多 n 跳（含寻路时的末次松弛）、最后一次计算。
        // k <= 2^52，故各步 j * 2^exponent 都能精确表示，无逐次上舍入误差。
        if (indegree > max_indegree_) return false;
        const auto k = 2 + static_cast<std::uint64_t>(indegree) * nodes_;
        const double largest = std::max({prefix_finish, duration, max_service_});
        int exponent = 0;
        std::frexp(largest, &exponent);
        if (exponent >= std::numeric_limits<double>::max_exponent - 52) return false;
        const double bound = std::ldexp(static_cast<double>(k), exponent);
        return std::min(duration, min_service_) > up(bound) - bound;
    }

private:
    static constexpr double inf = std::numeric_limits<double>::infinity();
    using Graph = std::vector<std::vector<NetworkNodeId>>;

    static bool binary64_nearest() {
        return std::numeric_limits<double>::is_iec559 && std::numeric_limits<double>::radix == 2 &&
               std::numeric_limits<double>::digits == 53 && std::fegetround() == FE_TONEAREST;
    }

    static bool reaches_all(const Graph& graph, NetworkNodeId root, const ProcessorSet& processors) {
        std::vector<unsigned char> seen(graph.size());
        std::vector<NetworkNodeId> stack{root};
        seen[root] = 1;
        while (!stack.empty()) {
            const auto node = stack.back();
            stack.pop_back();
            for (auto next : graph[node]) {
                if (seen[next]) continue;
                seen[next] = 1;
                stack.push_back(next);
            }
        }
        for (ProcessorId p = 0; p < processors.size(); ++p) {
            if (!seen[processors.get_processor(p).network_node_id]) return false;
        }
        return true;
    }

    bool valid_ = false;
    std::size_t nodes_ = 0;
    std::uint64_t max_indegree_ = std::numeric_limits<std::uint64_t>::max();
    double min_service_ = inf;
    double max_service_ = 0;
};

}  // namespace hcds::detail
