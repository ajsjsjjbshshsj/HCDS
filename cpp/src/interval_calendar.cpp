#include "hcds/interval_calendar.h"
#include "simulation_time.h"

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

}  // namespace hcds
