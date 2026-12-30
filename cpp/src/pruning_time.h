#pragma once

#include <algorithm>
#include <cmath>
#include <limits>

namespace hcds::detail {

// 只用于构造安全外界。正式预约、事件时刻和候选比较不做容差调整。
inline double up(double t) {
    return std::nextafter(t, std::numeric_limits<double>::infinity());
}

// 若 fl(start + duration) <= end，则实数和不超过 end 的后继浮点数。
// 向上包住减法误差，并用非负时长限制上界。
inline double latest_upper(double end, double duration) {
    return std::min(end, up(up(end) - duration));
}

}  // namespace hcds::detail
