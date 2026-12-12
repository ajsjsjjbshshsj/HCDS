#pragma once

#include <cmath>
#include <iostream>
#include <limits>
#include <stdexcept>

namespace test {

inline void check(bool ok, const char* message) {
    if (!ok) {
        throw std::runtime_error(message);
    }
}

template<class Exception, class Action>
void rejects(Action action, const char* message) {
    try {
        action();
    } catch (const Exception&) {
        return;
    }
    throw std::runtime_error(message);
}

inline constexpr double inf = std::numeric_limits<double>::infinity();
inline constexpr double invalid_nonnegative[] = {
    -1, inf, -inf, std::numeric_limits<double>::quiet_NaN()
};

}  // namespace test
