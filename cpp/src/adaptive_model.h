#pragma once

#include <cstdint>

namespace hcds::detail {
// Frozen on development seed 6100. Rebuild via examples/calibrate_step85.py.
inline constexpr std::uint64_t predicted_mask[] = {0xe0e0e080c8000e00ULL, 0x0000000000000000ULL};
inline constexpr std::uint64_t benefit_mask[] = {0xe0e0e080c8000e00ULL, 0x0000000000000000ULL};
}  // namespace hcds::detail
