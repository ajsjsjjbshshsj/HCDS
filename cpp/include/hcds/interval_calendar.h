#pragma once

#include <map>
#include <utility>

namespace hcds {

class IntervalCalendar {
public:
    // 从 ready 起查找最早可用的计算区间，不修改日历。零时长也须等到槽空闲。
    std::pair<double, double> find_earliest(
        double ready,
        double duration) const;

    // 插入左闭右开区间，允许首尾相接。忽略空区间，拒绝重叠或非法时间。
    void insert(double start, double finish);

private:
    std::map<double, double> intervals_;
};

}  // namespace hcds
