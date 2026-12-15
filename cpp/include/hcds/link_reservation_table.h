#pragma once

#include "hcds/simulation_types.h"

#include <map>
#include <vector>

namespace hcds {

class LinkReservationTable {
public:
    explicit LinkReservationTable(std::size_t link_count) : calendars_(link_count) {}
    HopRecord reserve(LinkId link, double earliest_start_s, double service_time_s);

private:
    // 各链路只存非空区间，键为开始时刻，值为结束时刻。
    std::vector<std::map<double, double>> calendars_;
};

}  // namespace hcds
