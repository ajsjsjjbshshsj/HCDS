#pragma once

#include <cmath>
#include <stdexcept>

namespace hcds::detail {

inline void validate_time(double seconds) {
    if (!std::isfinite(seconds) || seconds < 0) {
        throw std::invalid_argument("simulation time must be finite and nonnegative");
    }
}

// 两个操作数已校验为有限非负数。时间戳和统计量都可能溢出。
inline double add_time(double a, double b) {
    const double sum = a + b;
    if (!std::isfinite(sum)) {
        throw std::overflow_error("simulation time overflow");
    }
    return sum;
}

// 正时长若被大时间戳的舍入完全吞掉，继续模拟会错误地释放资源。
inline double finish_time(double start, double duration) {
    const double finish = add_time(start, duration);
    if (duration > 0 && finish == start) {
        throw std::overflow_error("positive duration cannot advance simulation clock");
    }
    return finish;
}

}  // namespace hcds::detail
