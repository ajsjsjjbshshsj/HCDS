#pragma once
#include <cstddef>

namespace hcds::detail {
// A fixed, pre-packing gate. It never rejects a placement. The tight envelope is
// always checked and any placement without a certificate still receives a trial.
inline bool select_scan(std::size_t remote_inputs, double upper, double lower, double duration) {
    return remote_inputs >= 8 && upper - lower <= duration;
}
}  // namespace hcds::detail
