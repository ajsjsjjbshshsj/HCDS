#pragma once

#include <map>
#include <optional>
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

    // 两项查询只给出乐观上界，不返回可直接提交的区间。最晚起点仅适用正时长。
    std::optional<double> latest_start_upper(double deadline, double duration) const;
    double free_time_upper(double start, double end) const;
    // 仅用于排除不可能过载的窗。严格判败仍须使用可用容量上界。
    double free_time_lower(double start, double end) const;

    double last_finish() const { return intervals_.empty() ? 0 : intervals_.rbegin()->second; }
    // 压力曲线只读取已提交的旧区间，不能在此写入预约。
    const std::map<double, double>& intervals() const { return intervals_; }

private:
    std::map<double, double> intervals_;
};

}  // namespace hcds
