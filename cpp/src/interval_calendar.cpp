#include "hcds/interval_calendar.h"
#include "simulation_time.h"
#include "pruning_time.h"

#include <iterator>
#include <stdexcept>

namespace hcds {

std::pair<double, double> IntervalCalendar::find_earliest(
    double ready,
    double duration) const {

    detail::validate_time(ready);
    detail::validate_time(duration);

    // 只有紧邻的前一段可能覆盖 ready，包括恰好在 ready 开始的预约。
    double start = ready;
    auto next = intervals_.upper_bound(ready);
    if (next != intervals_.begin()) {
        const auto prev = std::prev(next);
        if (prev->second > start) {
            start = prev->second;
        }
    }

    // 相邻预约之间没有空闲时刻，零时长计算也要跳过。
    for (; next != intervals_.end(); ++next) {
        if (start < next->first) {
            const double finish = detail::finish_time(start, duration);
            if (finish <= next->first) {
                return {start, finish};
            }
        }
        start = next->second;
    }
    return {start, detail::finish_time(start, duration)};
}

void IntervalCalendar::insert(
    double start,
    double finish) {

    detail::validate_time(start);
    detail::validate_time(finish);
    if (start > finish) {
        throw std::invalid_argument("start time must not exceed finish time");
    }
    if (start == finish) {
        return;
    }

    const auto next = intervals_.lower_bound(start);
    if (next != intervals_.end() && finish > next->first) {
        throw std::invalid_argument("overlap with next interval");
    }
    if (next != intervals_.begin() && std::prev(next)->second > start) {
        throw std::invalid_argument("overlap with previous interval");
    }
    intervals_.emplace_hint(next, start, finish);
}

std::optional<double> IntervalCalendar::latest_start_upper(double deadline, double duration) const {
    detail::validate_time(deadline);
    detail::validate_time(duration);
    if (duration == 0) throw std::invalid_argument("latest start requires positive duration");

    auto it = intervals_.lower_bound(deadline);
    double right = deadline;
    while (it != intervals_.begin()) {
        --it;
        const double left = it->second;
        // 从右向左。若连空隙的左端都放不下，任何更晚的起点也放不下。
        if (left < right && left + duration <= right) {
            return detail::latest_upper(right, duration);
        }
        right = it->first;
    }
    if (duration > right) return std::nullopt;
    return detail::latest_upper(right, duration);
}

namespace {

template<class Round>
double free_time(const std::map<double, double>& intervals, double start, double end, Round round) {
    detail::validate_time(start);
    detail::validate_time(end);
    if (start > end) throw std::invalid_argument("reversed capacity window");
    auto next = intervals.upper_bound(start);
    if (next != intervals.begin()) start = std::max(start, std::prev(next)->second);
    // 仅累加窗口内的空隙，避免从总长度中减去许多近似占用量。
    double free = 0;
    while (start < end) {
        const double right = next == intervals.end() ? end : std::min(end, next->first);
        if (right > start) free = round(free + round(right - start));
        if (right == end) break;
        start = next->second;
        ++next;
    }
    return free;
}

}  // namespace

double IntervalCalendar::free_time_upper(double start, double end) const {
    return free_time(intervals_, start, end, detail::up);
}

double IntervalCalendar::free_time_lower(double start, double end) const {
    return free_time(intervals_, start, end, [](double x) { return std::nextafter(x, 0.0); });
}

}  // namespace hcds
