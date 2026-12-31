#pragma once

#include "step45_cases.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <map>
#include <numeric>
#include <random>
#include <set>
#include <sstream>
#include <stdexcept>

namespace step86 {

struct Input {
    step45::Case c;
    std::string group, family, topology, arrival, speed, layout;
    unsigned seed = 0;
    int degree = 0;
    double target = 0, actual = 0, latency = 0;
    bool primary = false;
};

struct Rejected {
    std::string name, reason;
    double target, actual;
};

namespace inputs {
using hcds::Dag;
using hcds::TaskId;
using step45::Case;
namespace fs = std::filesystem;
constexpr double base_bandwidth = 16777216;  // bytes/s
constexpr double memory_mb = 100000;

// 同一基础图只改变处理器速度或路由布局。三种主对照的端到端服务量相同。
// 每条边按方向独立添加，机架间限制与末跳限制不共用日历。
inline void cluster(Input& x, int p, double bandwidth) {
    if (p < 4 || p % 4 || p > 64 || (x.layout != "blocked" && x.layout != "striped") ||
        (x.speed != "mixed" && x.speed != "reverse" && x.speed != "flat"))
        throw std::invalid_argument("invalid Step 8.6 cluster");
    auto& c = x.c;
    c.ps = {};
    c.net = {};
    c.bandwidth = bandwidth;
    const std::array<double, 4> speeds{500, 1000, 1000, 2000};
    for (int i = 0; i < p; ++i) {
        const auto node = c.net.add_node("p" + std::to_string(i));
        const auto index = x.speed == "reverse" ? (p - 1 - i) % 4 : i % 4;
        c.ps.add_processor(x.speed == "flat" ? 1000 : speeds[index], memory_mb, node);
    }
    auto wire = [&](std::size_t u, std::size_t v, double factor) {
        c.net.add_link(u, v, factor * bandwidth, x.latency);
    };
    if (x.topology == "direct") {
        for (int i = 0; i < p; ++i)
            for (int j = 0; j < p; ++j)
                if (i != j) wire(i, j, 1);
        return;
    }
    const auto core = c.net.add_node("core");
    if (x.topology == "last") {
        for (int i = 0; i < p; ++i) {
            wire(i, core, 2);
            wire(core, i, 2);
        }
        return;
    }
    const bool middle = x.topology == "middle";
    if (!middle && x.topology != "rack2" && x.topology != "rack4")
        throw std::invalid_argument("unknown Step 8.6 network");
    const int racks = x.topology == "rack4" ? 4 : 2;
    for (int r = 0; r < racks; ++r) {
        const auto rack = c.net.add_node("rack" + std::to_string(r));
        wire(rack, core, middle ? 4 : 1);
        if (!middle) wire(core, rack, 1);
    }
    for (int i = 0; i < p; ++i) {
        const auto rack = core + 1 + (x.layout == "striped" ? i % racks : i / (p / racks));
        wire(i, rack, 4);
        if (middle) wire(core, i, 2);
        else wire(rack, i, 4);
    }
}

// 这里每台机器都能容纳全部任务。按消息大小分桶，避免对每条边重复跑 P(P-1) 次寻路。
inline double validate(Case const& c, int& degree) {
    const auto n = c.dag.tasks().size(), p = c.ps.size();
    if (!n || p < 2 || !c.dag.is_acyclic()) throw std::invalid_argument("invalid Step 8.6 DAG");
    hcds::validate_processor_network_mapping(c.ps, c.net);
    std::vector<int> incoming(n);
    std::map<double, std::size_t> counts;
    std::size_t edges = 0;
    double compute = 0;
    for (const auto& t : c.dag.tasks()) {
        double sum = 0;
        for (std::size_t i = 0; i < p; ++i) sum += c.ps.execution_time(t, i);
        compute += sum / p;
        for (const auto& e : c.dag.adjacency()[t.id]) {
            ++incoming[e.to];
            ++edges;
            if (e.data_size_bytes > 0) ++counts[e.data_size_bytes];
        }
    }
    if (!std::isfinite(compute) || compute <= 0 || counts.empty())
        throw std::invalid_argument("empty Step 8.6 compute or traffic");
    degree = *std::max_element(incoming.begin(), incoming.end());
    double traffic = 0;
    for (const auto& [bytes, frequency] : counts) {
        double sum = 0;
        for (std::size_t i = 0; i < p; ++i) {
            for (std::size_t j = 0; j < p; ++j) {
                if (i == j) continue;
                const auto r = c.net.find_route(c.ps.get_processor(i).network_node_id,
                                                c.ps.get_processor(j).network_node_id, bytes);
                if (!r) throw std::domain_error("unreachable Step 8.6 route");
                sum += r->estimated_time_s;
            }
        }
        traffic += frequency * (sum / (p * (p - 1)));
    }
    const auto actual = (traffic / edges) / (compute / n);
    if (!std::isfinite(actual) || actual <= 0) throw std::domain_error("invalid Step 8.6 CCR");
    return actual;
}

// 调整所有链路的带宽，保持同一图的计算量与整数字节不动。只对零时延组精确缩放。
inline void configure(Input& x, int p) {
    cluster(x, p, base_bandwidth);
    x.actual = validate(x.c, x.degree);
    if (!x.target) return;
    if (x.target < 0 || x.latency != 0) throw std::invalid_argument("invalid CCR calibration");
    cluster(x, p, base_bandwidth * x.actual / x.target);
    x.actual = validate(x.c, x.degree);
    if (std::abs(x.actual - x.target) > 1e-10 * x.target)
        throw std::domain_error("CCR calibration outside tolerance");
}

// 每波 32 个生产者、8 个主汇合和 10 个双输入接收者。生产者成对调节耗时，
// 入度变化时将相同字节预算分配给更多前驱。取模抽样保证跨编译器复现。
inline Dag joins(int n, int degree, bool spread, unsigned seed) {
    if (n <= 0 || n % 50 || degree < 2 || degree > 32 || (degree & (degree - 1)))
        throw std::invalid_argument("invalid join shape");
    Dag dag;
    std::mt19937 rng(seed);
    for (int wave = 0; wave < n / 50; ++wave) {
        const TaskId base = dag.tasks().size();
        std::array<TaskId, 32> src{};
        std::iota(src.begin(), src.end(), base);
        for (unsigned i = 32; i > 1; --i) std::swap(src[i - 1], src[rng() % i]);
        for (unsigned i = 0; i < 32; i += 2) {
            const double change = 125 * (1 + rng() % 7);
            for (unsigned j = 0; j < 2; ++j) {
                const auto t = dag.add_task(spread ? 1000 + (j ? change : -change) : 1000, 64);
                if (wave) dag.add_dependency(base - 18 + (i + j) % 18, t, 0);
            }
        }
        for (int i = 0; i < 18; ++i) {
            const int k = i < 8 ? degree : 2;
            const double volume = i < 8 ? base_bandwidth * (4 << (i % 3)) : base_bandwidth / 2;
            const auto t = dag.add_task(125 * (1 + rng() % 16), 128);
            for (int j = 0; j < k; ++j)
                dag.add_dependency(src[(2 * i + j) % 32], t, volume / k * (j % 2 ? 1.5 : 0.5));
        }
    }
    return dag;
}

inline Input synthetic(int n, int k, unsigned seed, int p, const std::string& topology,
                       const std::string& arrival, std::string speed = "mixed",
                       std::string layout = "blocked", double target = 0, double latency = 0) {
    Input x;
    x.family = "join";
    x.group = "join_" + std::to_string(n) + "_k" + std::to_string(k) + "_s" + std::to_string(seed);
    x.seed = seed;
    x.topology = topology;
    x.arrival = arrival;
    x.speed = std::move(speed);
    x.layout = std::move(layout);
    x.target = target;
    x.latency = latency;
    if (arrival != "burst" && arrival != "spread") throw std::invalid_argument("invalid arrival");
    x.c.name = x.group + "_p" + std::to_string(p) + "_" + topology + "_" + arrival + "_" +
               x.speed + "_" + x.layout + "_d" + std::to_string(static_cast<int>(target * 10)) +
               (latency ? "_lat" : "");
    x.c.dag = joins(n, k, arrival == "spread", seed);
    configure(x, p);
    return x;
}

inline Dag parse_public(std::istream& stream) {
    // 必须完整消费每行，避免第三列误作下一任务的 MI。
    std::string line;
    auto row = [&](auto&... fields) {
        if (!std::getline(stream, line)) throw std::invalid_argument("truncated public file");
        std::istringstream in(line);
        if (!(in >> ... >> fields) || !(in >> std::ws).eof())
            throw std::invalid_argument("invalid public record");
    };
    int n = 0, m = 0;
    row(n, m);
    if (n <= 0 || m <= 0 || n > 100000 || m > 1000000)
        throw std::invalid_argument("invalid public shape");
    Dag dag;
    for (int i = 0; i < n; ++i) {
        double mi, mb;
        row(mi, mb);
        if (mi <= 0 || mb <= 0 || mb > memory_mb) throw std::invalid_argument("invalid public task");
        dag.add_task(mi, mb);
    }
    for (int i = 0; i < m; ++i) {
        int u, v;
        long long bytes;
        row(u, v, bytes);
        if (u < 0 || u >= n || v < 0 || v >= n || bytes < 0 || bytes > 9007199254740991LL)
            throw std::invalid_argument("invalid public edge");
        dag.add_dependency(u, v, static_cast<double>(bytes));
    }
    if ((stream >> std::ws).peek() != std::char_traits<char>::eof() || !dag.is_acyclic())
        throw std::invalid_argument("public graph cycle or trailing data");
    return dag;
}

inline void add_public(std::vector<Input>& result, const fs::path& dir) {
    std::ifstream names(dir / "index.txt");
    if (!names) throw std::runtime_error("public index missing");
    std::set<std::string> seen;
    std::string id;
    while (std::getline(names, id)) {
        if (!id.empty() && id.back() == '\r') id.pop_back();
        if (id.empty() || id.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-") !=
                std::string::npos || !seen.insert(id).second)
            throw std::invalid_argument("invalid public id");
        std::ifstream file(dir / (id + ".txt"));
        if (!file) throw std::runtime_error("public instance missing: " + id);
        const auto dag = parse_public(file);
        for (const std::string topology : {"direct", "last", "middle", "middle5"}) {
            Input x;
            x.family = "public";
            x.group = "public_" + id;
            x.arrival = "na";
            x.speed = "mixed";
            x.layout = "blocked";
            x.target = topology == "middle5" ? 5 : 0;
            x.topology = x.target ? "middle" : topology;
            x.c.name = x.group + "_" + topology;
            x.c.dag = dag;
            configure(x, 8);
            result.push_back(std::move(x));
        }
    }
    if (names.bad() || seen.empty()) throw std::runtime_error("empty or unreadable public index");
}

inline std::vector<Input> synthetic_cases() {
    std::vector<Input> rows;
    for (unsigned seed : {86001u, 86002u}) {
        for (int k : {2, 4, 8, 16, 32}) {
            for (const std::string arrival : {"burst", "spread"}) {
                for (const std::string topology : {"direct", "last", "middle"}) {
                    auto x = synthetic(100, k, seed, 8, topology, arrival);
                    x.primary = true;
                    rows.push_back(std::move(x));
                }
            }
        }
    }
    auto extra = [&](int n, int p, std::string topology = "middle", std::string speed = "mixed",
                     std::string layout = "blocked", double target = 0, double latency = 0) {
        rows.push_back(synthetic(n, 16, 86001u, p, topology, "burst", speed, layout, target, latency));
    };
    for (int n : {50, 250, 500, 1000}) extra(n, 8);
    for (int p : {4, 16, 32, 64}) extra(100, p);
    extra(1000, 64);
    for (const auto speed : {"flat", "reverse"}) extra(100, 8, "middle", speed);
    for (const auto net : {"rack2", "rack4"})
        for (const auto layout : {"blocked", "striped"}) extra(100, 8, net, "mixed", layout);
    extra(100, 8, "middle", "mixed", "blocked", 0, 1.0 / 1024);
    for (double target : {0.1, 1., 2.5, 5., 10.})
        extra(100, 8, "middle", "mixed", "blocked", target);
    for (const std::string family : {"chain", "small"}) {
        Input x;
        x.family = family;
        x.seed = 86001u;
        const int n = family == "chain" ? 100 : 24;
        x.group = x.c.name = family + "_" + std::to_string(n) + "_s86001";
        x.topology = "middle";
        x.arrival = "na";
        x.speed = "mixed";
        x.layout = "blocked";
        std::mt19937 rng(x.seed);
        for (int i = 0; i < n; ++i) {
            const auto t = x.c.dag.add_task(125 * (1 + rng() % 16), 64);
            if (i) x.c.dag.add_dependency(t - 1, t, base_bandwidth);
        }
        configure(x, 8);
        rows.push_back(std::move(x));
    }
    return rows;
}
}  // namespace inputs

inline std::vector<Input> cases(const std::filesystem::path& public_dir) {
    auto rows = inputs::synthetic_cases();
    inputs::add_public(rows, public_dir);
    return rows;
}

// 单独构造不可能达到的目标，避免将时延底限误当作数据量缩放误差。
inline std::vector<Rejected> rejected() {
    auto x = inputs::synthetic(100, 16, 86001u, 8, "middle", "burst", "mixed", "blocked", 0, 1);
    const auto& graph = x.c.dag;
    double edges = 0, positive = 0, compute = 0;
    for (const auto& t : graph.tasks()) {
        for (std::size_t i = 0; i < x.c.ps.size(); ++i)
            compute += x.c.ps.execution_time(t, i) / x.c.ps.size();
        for (const auto& e : graph.adjacency()[t.id]) {
            ++edges;
            if (e.data_size_bytes > 0) ++positive;
        }
    }
    // middle 的每个不同处理器对恰有 3 跳。
    const double floor = (3 * x.latency * positive / edges) / (compute / graph.tasks().size());
    if (floor <= 0.1) throw std::logic_error("unexpected feasible latency probe");
    return {{x.c.name + "_reject", "latency_floor_above_target", 0.1, x.actual}};
}

}  // namespace step86
