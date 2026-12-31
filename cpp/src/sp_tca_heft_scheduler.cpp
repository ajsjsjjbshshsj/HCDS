#include "pruning.h"
#include "pruning_time.h"

#include <algorithm>
#include <cfenv>
#include <cmath>
#include <limits>
#include <tuple>
#include <utility>

namespace hcds::detail {

PruningPass::PruningPass(PruningLevel level, bool audit_enabled, std::size_t link_count,
                         PlanningWork* work)
    : level_(level), record_(audit_enabled),
      windows_(level >= PruningLevel::Capacity ? link_count : 0), work_(work),
      propagate_(level == PruningLevel::Propagate || level == PruningLevel::PropagateFast ||
                 level == PruningLevel::PropagateExhaustive) {
    switch (level) {
    case PruningLevel::Suffix: scan_ = ScanMode::Suffix; break;
    case PruningLevel::Limited: scan_ = ScanMode::Limited; break;
    case PruningLevel::Fast:
    case PruningLevel::PropagateFast: scan_ = ScanMode::Fast; break;
    case PruningLevel::Exhaustive:
    case PruningLevel::PropagateExhaustive: scan_ = ScanMode::Exhaustive; break;
    default: break;
    }
    if (scan_) {
        jobs_.resize(link_count);
        storage_bytes_ = jobs_.capacity() * sizeof(std::vector<WindowHop>);
    }
}

std::vector<BoundedPosition> PruningPass::prepare(
    const Task& task, const std::vector<Input>& inputs, const ProcessorSet& ps,
    PlanningRoutes& routes, const TcaHeftResult& prefix,
    const std::vector<IntervalCalendar>& slots) const {
    std::vector<BoundedPosition> positions;
    positions.reserve(ps.size());
    const bool nearest = std::numeric_limits<double>::is_iec559 && std::fegetround() == FE_TONEAREST;
    for (ProcessorId p = 0; p < ps.size(); ++p) {
        if (!ps.is_memory_feasible(p, task.memory_demand_mb)) continue;
        auto pos = prepare_one(p, ps.execution_time(task, p), inputs, ps, routes, prefix,
                               slots[p], nearest);
        if (pos) positions.push_back(std::move(*pos));
    }
    std::sort(positions.begin(), positions.end(), [](const auto& a, const auto& b) {
        return std::tie(a.lower, a.processor) < std::tie(b.lower, b.processor);
    });
    return positions;
}

std::optional<BoundedPosition> PruningPass::prepare_one(
    ProcessorId p, double duration, const std::vector<Input>& inputs, const ProcessorSet& ps,
    PlanningRoutes& routes, const TcaHeftResult& prefix, const IntervalCalendar& slot,
    bool nearest) {
    BoundedPosition pos{p, duration};
    double ready = 0;
    bool reached = true;
    bool zero = pos.duration == 0;
    // 串行上界涵盖旧日历末端、候选的所有服务和计算。若最短正时长在
    // 此范围内可能被舍入吞掉，必须让原试排处理，不能剪掉可能报错的位置。
    double serial = prefix.predicted_makespan;
    double shortest = zero ? std::numeric_limits<double>::infinity() : pos.duration;
    const auto target = ps.get_processor(p).network_node_id;
    for (const auto& input : inputs) {
        const auto from = prefix.plan.processor_for_task[input.source];
        double arrival = prefix.finish_times[input.source];
        if (from != p && input.bytes > 0) {
            const auto source = ps.get_processor(from).network_node_id;
            auto route = routes.find(source, target, input.bytes);
            if (!route) {
                reached = false;
                break;
            }
            if (routes.work) routes.work->prepared_hops += route->links.size();
            if (pos.inputs.empty()) pos.inputs.reserve(inputs.size());
            pos.inputs.push_back({std::move(*route), arrival, input.bytes});
            // 与 Full 使用完全相同的逐跳加法次序，不能一次性加路径总长。
            for (const auto id : pos.inputs.back().route.links) {
                const double t = routes.topology.get_link(id).service_time_s(input.bytes);
                if (t == 0) zero = true;
                else shortest = std::min(shortest, t);
                arrival += t;
                serial += t;
            }
        }
        ready = std::max(ready, arrival);
    }
    serial += pos.duration;
    const bool uncertain = !nearest || !std::isfinite(serial) || shortest <= up(serial) - serial;
    if (!reached) {
        if (!uncertain) return std::nullopt;
        // 不可达边之前的输入仍可能先触发 Full 的精度异常。
        pos.verify_unreachable = true;
    }
    if (uncertain) {
        pos.fallback = Screening::NumericFallback;
    } else if (zero) {
        pos.fallback = Screening::ZeroFallback;
    } else {
        pos.lower = slot.find_earliest(ready, pos.duration).second;
    }
    return pos;
}

// 假设能追平 U，每一跳的实际结束时刻不超过 U，舍入损失最多为 U 处的
// 一个浮点间距。需求向下取界，截止时刻与可用容量向上取界。
template<bool Direct>
Screening PruningPass::check_capacity(
    const BoundedPosition& pos, double deadline, double rounding,
    const NetworkTopology& net, const std::vector<IntervalCalendar>& links,
    Screening cut, ScreeningRecord& row) {
    for (const auto id : touched_) {
        windows_[id] = {};
        if constexpr (Direct) {
            if (scan_) jobs_[id].clear();
        }
    }
    touched_.clear();
    for (std::size_t i = 0; i < pos.inputs.size(); ++i) {
        const auto& input = pos.inputs[i];
        const auto& path = input.route.links;
        releases_.clear();
        double ready = input.release;
        for (auto id : path) {
            releases_.push_back(ready);
            const auto service = net.get_link(id).service_time_s(input.bytes);
            if constexpr (Direct) {
                // 只有后继跳需要此界。只读旧日历，不能把临时预约再次扣成容量。
                if (propagate_ && releases_.size() < path.size()) {
                    const auto slot = links[id].find_earliest(ready, service);
                    if (work_) {
                        ++work_->propagations;
                        work_->delayed += slot.first > ready;
                    }
                    ready = slot.second;
                    continue;
                }
            }
            ready += service;
        }
        double end = deadline;
        for (std::size_t k = path.size(); k-- > 0;) {
            const LinkId id = path[k];
            const double service = net.get_link(id).service_time_s(input.bytes);
            auto& w = windows_[id];
            if (w.demand == 0) {
                touched_.push_back(id);
                w.begin = releases_[k];
            }
            w.begin = std::min(w.begin, releases_[k]);
            w.end = std::max(w.end, end);
            const double lower = std::nextafter(service - rounding, 0.0);
            if (lower <= 0 || end < releases_[k] || (Direct && end == releases_[k]))
                return Screening::NumericFallback;
            if constexpr (Direct) {
                if (scan_) {
                    auto& jobs = jobs_[id];
                    const auto old = jobs.capacity();
                    jobs.push_back({releases_[k], end, lower, i, k});
                    if (work_ && jobs.capacity() != old) {
                        storage_bytes_ += (jobs.capacity() - old) * sizeof(WindowHop);
                        work_->peak_bytes = std::max(work_->peak_bytes, storage_bytes_);
                    }
                }
            }
            w.demand = std::nextafter(w.demand + lower, 0.0);
            if (w.demand == 0) return Screening::NumericFallback;
            // 本跳的最晚起点同时也是上一跳截止时刻的上界。
            end = latest_upper(end, service);
        }
    }
    for (const auto id : touched_) {
        const auto& w = windows_[id];
        if constexpr (Direct) {
            if (work_) {
                ++work_->envelopes;
                ++work_->calendar_queries;
            }
        }
        const double available = links[id].free_time_upper(w.begin, w.end);
        if (w.demand > available) {
            row.proof = CapacityProof{id, deadline, w.begin, w.end, w.demand, available};
            return cut;
        }
    }
    if constexpr (Direct) {
        if (scan_) return check_subwindows(deadline, links, row);
    }
    return Screening::Evaluated;
}

Screening PruningPass::check_subwindows(double deadline, const std::vector<IntervalCalendar>& links,
                                        ScreeningRecord& row) {
    // 全部单窗通过后才做增量检查。一个跳的唯一紧窗就是刚检查过的包络。
    for (const auto id : touched_) {
        const auto& jobs = jobs_[id];
        if (jobs.size() < 2) continue;
        ScanWork stats;
        const auto hit = scan_windows(jobs, links[id], *scan_, stats);
        if (work_) {
            ++work_->shared;
            work_->multiple += std::any_of(jobs.begin(), jobs.end(), [&](const auto& h) {
                return h.deadline != jobs.front().deadline;
            });
            work_->windows += stats.windows;
            work_->calendar_queries += stats.queries;
            work_->ambiguous += stats.ambiguous;
            work_->peak_bytes = std::max(work_->peak_bytes, storage_bytes_ + stats.peak_bytes);
        }
        if (hit) {
            row.proof = CapacityProof{id, deadline, hit->begin, hit->end, hit->demand, hit->available};
            row.subwindow = true;
            if (work_) ++work_->subwindow;
            return Screening::Capacity;
        }
    }
    return Screening::Evaluated;
}

ScreeningRecord PruningPass::screen(TaskId task, const BoundedPosition& pos, std::optional<double> upper,
                            const NetworkTopology& net, const IntervalCalendar& slot,
                            const std::vector<IntervalCalendar>& links) {
    ScreeningRecord row{task, pos.processor, pos.fallback, pos.lower, upper};
    if (row.action == Screening::Evaluated && level_ >= PruningLevel::NoQueue && upper) {
        const double u = *upper;
        if (record_) row.checks = 1;
        if (pos.lower > up(u)) {
            row.action = Screening::LowerBound;
        } else if (pos.lower > u || !std::isfinite(up(u))) {
            // 仅差一个相邻浮点数时保留原试排，不改变胜出比较键。
            row.action = Screening::NumericFallback;
        } else if (level_ >= PruningLevel::Capacity && !pos.inputs.empty()) {
            if (record_) row.checks = 2;
            if (level_ >= PruningLevel::Tight) {
                const auto tight = slot.latest_start_upper(u, pos.duration);
                row.action = tight ? check_capacity<true>(pos, *tight, up(u) - u, net, links,
                                                           Screening::Capacity, row)
                                   : Screening::NumericFallback;
                return row;
            }
            const double loose = latest_upper(u, pos.duration);
            row.action = check_capacity<false>(pos, loose, up(u) - u, net, links, Screening::Capacity, row);
            if (row.action == Screening::Evaluated && level_ == PruningLevel::SlotDeadline) {
                if (record_) row.checks = 3;
                const auto tight = slot.latest_start_upper(u, pos.duration);
                if (!tight) {
                    row.action = Screening::NumericFallback;
                } else if (*tight < loose) {
                    if (record_) row.checks = 4;
                    row.action = check_capacity<false>(pos, *tight, up(u) - u, net, links,
                                                       Screening::SlotDeadline, row);
                }
            }
        }
    }
    return row;
}

void PruningPass::record(const ScreeningRecord& row) {
    ++counts.feasible;
    if (record_) audit.push_back(row);
    switch (row.action) {
    case Screening::BeforeRoute: ++counts.by_pre; return;
    case Screening::Partial: ++counts.by_stop; return;
    case Screening::LowerBound: ++counts.by_lower_bound; return;
    case Screening::Capacity: ++counts.by_capacity; return;
    case Screening::SlotDeadline: ++counts.by_slot; return;
    case Screening::ZeroFallback: ++counts.zero_fallback; break;
    case Screening::NumericFallback: ++counts.numeric_fallback; break;
    case Screening::Evaluated: break;
    }
    ++counts.evaluated;
}

}  // namespace hcds::detail
