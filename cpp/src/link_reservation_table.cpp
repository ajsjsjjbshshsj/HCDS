#include "hcds/link_reservation_table.h"
#include "simulation_time.h"

#include <iterator>

namespace hcds {

HopRecord LinkReservationTable::reserve(LinkId link, double earliest, double duration) {
    detail::validate_time(earliest);
    detail::validate_time(duration);
    auto& calendar = calendars_.at(link);
    if (duration == 0) {
        return {link, earliest, earliest, 0};
    }

    double start = earliest;
    auto next = calendar.upper_bound(start);
    // 已有预约互不重叠，只有紧邻的前一个区间可能覆盖申请时刻。
    if (next != calendar.begin() && std::prev(next)->second > start) {
        start = std::prev(next)->second;
    }
    double finish = detail::finish_time(start, duration);
    while (next != calendar.end() && finish > next->first) {
        start = next->second;
        finish = detail::finish_time(start, duration);
        ++next;
    }
    calendar.emplace_hint(next, start, finish);
    return {link, start, finish, start - earliest};
}

}  // namespace hcds
