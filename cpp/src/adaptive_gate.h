#pragma once

#include "adaptive_model.h"
#include "pruning.h"

#include <map>

namespace hcds::detail {

inline bool predicts(int stage, int bin) {
    return (predicted_mask[stage - 1] >> bin) & 1;
}
inline bool net_gain(int stage, int bin) {
    return (benefit_mask[stage - 1] >> bin) & 1;
}

// 不做额外寻路。末跳重复只是共享的廉价代理，中间跳也可能共享。
inline int feature_bin(const BoundedPosition& pos, double u,
                       const std::vector<IntervalCalendar>& links,
                       std::vector<unsigned char>& marks) {
    const auto n = pos.inputs.size();
    const int size = n <= 1 ? 0 : n == 2 ? 1 : n <= 4 ? 2 : 3;
    bool old = false, shared = false;
    for (const auto& x : pos.inputs) {
        const auto& path = x.route.links;
        if (path.empty()) continue;
        auto& mark = marks[path.back()];
        shared |= mark != 0;
        mark = 1;
        if (!old) {
            for (auto id : path) {
                if (links[id].last_finish() > x.release) {
                    old = true;
                    break;
                }
            }
        }
        if (shared && old) break;
    }
    for (const auto& x : pos.inputs)
        if (!x.route.links.empty()) marks[x.route.links.back()] = 0;
    const auto gap = u - pos.lower;
    const int slack = gap == 0 ? 0 : gap <= pos.duration ? 1 : gap <= 4 * pos.duration ? 2 : 3;
    return 16 * size + 8 * old + 4 * shared + slack;
}

struct Pressure {
    bool envelope = false;
    bool shared = false;
};

// 只预测是否值得验窗。即使需求密度超过 1，也必须由原轴的严格证据判败。
inline Pressure pressure_curve(const BoundedPosition& pos, double u,
                               const NetworkTopology& net, const IntervalCalendar& slot,
                               const std::vector<IntervalCalendar>& links) {
    const auto latest = slot.latest_start_upper(u, pos.duration);
    if (!latest) return {};
    struct Curve {
        std::map<double, double> events;
        std::size_t count = 0;
    };
    std::map<LinkId, Curve> curves;
    std::vector<double> starts;
    for (const auto& x : pos.inputs) {
        starts.clear();
        auto release = x.release;
        for (auto id : x.route.links) {
            starts.push_back(release);
            release += net.get_link(id).service_time_s(x.bytes);
        }
        auto end = *latest;
        for (std::size_t k = starts.size(); k-- > 0;) {
            const auto id = x.route.links[k];
            const auto service = net.get_link(id).service_time_s(x.bytes);
            if (!(starts[k] < end)) return {};
            const double density = service / (end - starts[k]);
            if (!std::isfinite(density)) return {};
            auto& curve = curves[id];
            ++curve.count;
            curve.events[starts[k]] += density;
            curve.events[end] -= density;
            end = latest_upper(end, service);
        }
    }
    Pressure p;
    for (auto& [id, curve] : curves) {
        auto& events = curve.events;
        const double left = events.begin()->first, right = events.rbegin()->first;
        const auto& old = links[id].intervals();
        auto it = old.lower_bound(left);
        if (it != old.begin()) --it;
        for (; it != old.end() && it->first < right; ++it) {
            if (it->second <= left) continue;
            events[std::max(left, it->first)] += 1;
            events[std::min(right, it->second)] -= 1;
        }
        double density = 0;
        for (const auto& [time, delta] : events) {
            if (time >= right) break;
            density += delta;
            if (density > 1) {
                p.envelope = true;
                p.shared |= curve.count > 1;
                break;
            }
        }
    }
    return p;
}

}  // namespace hcds::detail
