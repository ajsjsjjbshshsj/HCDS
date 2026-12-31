#pragma once

#include "hcds/interval_calendar.h"
#include "pruning_time.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <optional>
#include <vector>

namespace hcds::detail {

struct WindowHop {
    double release, deadline, demand;
    std::size_t input, hop;
};

struct WindowHit {
    double begin, end, demand, available;
};

struct ScanWork {
    std::size_t windows = 0, queries = 0, peak_bytes = 0, ambiguous = 0;
};

enum class ScanMode { Suffix, Limited, Fast, Exhaustive };

namespace windows {

using Jobs = std::vector<WindowHop>;
using Order = std::vector<const WindowHop*>;

// 所有方法共用原轴证据。需求按输入顺序逐项向下舍入，保留容量相等的候选。
inline std::optional<WindowHit> verify(const Jobs& jobs, const IntervalCalendar& calendar,
                                       double a, double b, ScanWork& work) {
    double demand = 0;
    for (const auto& x : jobs) {
        if (x.release >= a && x.deadline <= b) {
            demand = std::nextafter(demand + x.demand, 0.0);
        }
    }
    ++work.queries;
    const double available = calendar.free_time_upper(a, b);
    if (demand > available) return WindowHit{a, b, demand, available};
    return std::nullopt;
}

inline std::optional<WindowHit> suffix(const Jobs& jobs, const IntervalCalendar& calendar,
                                       ScanWork& work, Order& order) {
    const double b = jobs.front().deadline;
    std::sort(order.begin(), order.end(), [](auto x, auto y) { return x->release > y->release; });
    double upper = 0;
    for (std::size_t i = 0; i < order.size();) {
        const auto a = order[i]->release;
        do {
            upper = up(upper + order[i++]->demand);
        } while (i < order.size() && order[i]->release == a);
        ++work.windows;
        ++work.queries;
        // 只跳过可证明不会判败的窗，不用排序后的需求和直接判败。
        if (upper <= calendar.free_time_lower(a, b)) continue;
        if (auto hit = verify(jobs, calendar, a, b, work)) return hit;
        ++work.ambiguous;
    }
    return std::nullopt;
}

// 截止递增，释放递减。已插入跳的最晚释放是当前右端可形成非空集合的最大左端。
inline std::optional<WindowHit> enumerate(const Jobs& jobs, const IntervalCalendar& calendar,
                                          ScanWork& work, const Order& order,
                                          const std::vector<double>& releases, bool limited) {
    double last = 0;
    for (std::size_t i = 0; i < order.size();) {
        const auto b = order[i]->deadline;
        do {
            last = std::max(last, order[i++]->release);
        } while (i < order.size() && order[i]->deadline == b);
        auto it = std::upper_bound(releases.begin(), releases.end(), last);
        while (it != releases.begin()) {
            ++work.windows;
            if (auto hit = verify(jobs, calendar, *--it, b, work)) return hit;
            if (limited && work.windows == 4) return std::nullopt;
        }
    }
    return std::nullopt;
}

// W1 的 Θ 树只负责定位。total 为已插入需求之和的上界，
// completion 为最大 (空闲时间轴释放 + 后缀需求) 的上界，first 记录该后缀。
struct Node {
    double total = 0, completion = 0;
    std::size_t first = 0;
};

inline Node merge(const Node& left, const Node& right) {
    if (!left.total) return right;
    if (!right.total) return left;
    const double from_left = up(left.completion + right.total);
    const double sum = up(left.total + right.total);
    if (from_left > right.completion) return {sum, from_left, left.first};
    return {sum, right.completion, right.first};
}

inline std::optional<WindowHit> fast(const Jobs& jobs, const IntervalCalendar& calendar,
                                     ScanWork& work, const Order& order,
                                     const std::vector<double>& releases) {
    std::size_t base = 1;
    while (base < releases.size()) base *= 2;
    std::vector<Node> tree(2 * base);
    work.peak_bytes += tree.capacity() * sizeof(Node);
    // 以最早释放为零点。按相邻区段累加，避免相减两个大而相近的浮点前缀。
    double free_upper = 0;
    for (std::size_t k = 0; k < releases.size(); ++k) {
        if (k) {
            ++work.queries;
            free_upper = up(free_upper + calendar.free_time_upper(releases[k - 1], releases[k]));
        }
        tree[base + k] = {0, free_upper, k};
    }
    double previous = releases.front(), free_lower = 0;
    for (std::size_t i = 0; i < order.size();) {
        const auto b = order[i]->deadline;
        do {
            const auto& x = *order[i++];
            auto it = std::lower_bound(releases.begin(), releases.end(), x.release);
            std::size_t p = base + static_cast<std::size_t>(it - releases.begin());
            auto& leaf = tree[p];
            leaf.total = up(leaf.total + x.demand);
            leaf.completion = up(leaf.completion + x.demand);
            while ((p /= 2) > 0) tree[p] = merge(tree[p * 2], tree[p * 2 + 1]);
        } while (i < order.size() && order[i]->deadline == b);
        ++work.windows;
        ++work.queries;
        free_lower = std::nextafter(free_lower + calendar.free_time_lower(previous, b), 0.0);
        previous = b;
        if (tree[1].completion <= free_lower) continue;
        if (auto hit = verify(jobs, calendar, releases[tree[1].first], b, work)) return hit;
        // 界相交时，近似极大值所在窗可能掩盖另一严格过载窗。
        ++work.ambiguous;
        return enumerate(jobs, calendar, work, order, releases, false);
    }
    return std::nullopt;
}

}  // namespace windows

inline std::optional<WindowHit> scan_windows(const std::vector<WindowHop>& jobs,
                                            const IntervalCalendar& calendar,
                                            ScanMode mode, ScanWork& work) {
    work = {};
    if (jobs.empty()) return std::nullopt;
    bool common = true;
    for (const auto& x : jobs) {
        if (!(x.release >= 0 && x.release < x.deadline && std::isfinite(x.deadline) &&
              x.demand > 0 && std::isfinite(x.demand))) return std::nullopt;
        common = common && x.deadline == jobs.front().deadline;
    }
    if (!common && mode == ScanMode::Suffix) return std::nullopt;
    windows::Order order;
    order.reserve(jobs.size());
    for (const auto& x : jobs) order.push_back(&x);
    work.peak_bytes = order.capacity() * sizeof(order.front());
    if (common && mode != ScanMode::Exhaustive) {
        return windows::suffix(jobs, calendar, work, order);
    }
    std::sort(order.begin(), order.end(), [](auto x, auto y) { return x->deadline < y->deadline; });
    std::vector<double> releases;
    releases.reserve(jobs.size());
    for (const auto& x : jobs) releases.push_back(x.release);
    work.peak_bytes += releases.capacity() * sizeof(double);
    std::sort(releases.begin(), releases.end());
    releases.erase(std::unique(releases.begin(), releases.end()), releases.end());
    if (mode == ScanMode::Fast) return windows::fast(jobs, calendar, work, order, releases);
    return windows::enumerate(jobs, calendar, work, order, releases, mode == ScanMode::Limited);
}

}  // namespace hcds::detail
