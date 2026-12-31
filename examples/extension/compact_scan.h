#pragma once

#include "window_scan.h"

#include <array>
#include <cstdint>
#include <iterator>

namespace hcds::detail {
namespace compact {

// The caller has already checked the envelope. With two jobs every other
// nonempty endpoint window contains only one job, possibly inside a wider gap.
inline std::optional<WindowHit> pair(const windows::Jobs& jobs,
                                     const IntervalCalendar& calendar, ScanWork& work,
                                     double left, double right) {
    for (const auto& h : jobs) {
        if (h.release == left && h.deadline == right) continue;
        // For a singleton, D = down(p). Even when the subtraction rounds up,
        // this fits in the idle tail, and hence in every window containing h.
        if (h.demand <= h.deadline - std::max(h.release, calendar.last_finish())) continue;
        ++work.windows;
        if (auto hit = windows::verify(jobs, calendar, h.release, h.deadline, work)) return hit;
        if (h.release > left && h.deadline < right) {
            // Nested endpoints. Do not assume monotonicity of rounded sums
            // from the calendar when widening a window to either side.
            ++work.windows;
            if (auto hit = windows::verify(jobs, calendar, left, h.deadline, work)) return hit;
            ++work.windows;
            if (auto hit = windows::verify(jobs, calendar, h.release, right, work)) return hit;
        }
    }
    return std::nullopt;
}

// Prove that disjoint pieces of old free time cover all demands that can
// occur in proper subwindows. A failed construction says nothing about loss.
inline bool fits(const WindowHop** order, std::size_t count,
                 const IntervalCalendar& calendar, double left, double right, ScanWork& work) {
    std::sort(order, order + count, [](const auto* a, const auto* b) {
        if (a->release != b->release) return a->release > b->release;
        return a->deadline > b->deadline;
    });
    const auto& old = calendar.intervals();
    auto next = old.begin();
    if (calendar.last_finish() > left) {
        ++work.queries;
        next = old.lower_bound(right);
    }
    double end = right;
    for (std::size_t i = 0; i < count; ++i) {
        const auto& h = *order[i];
        end = std::min(end, h.deadline);
        // end only decreases. Cross each old reservation at most once.
        for (;;) {
            const auto prev = next == old.begin() ? old.end() : std::prev(next);
            const double start = end - h.demand;
            if (start <= h.release) return false;
            if (prev == old.end() || start > prev->second) {
                // Rounding outward leaves at least h.demand inside this gap.
                end = std::nextafter(start, 0.0);
                break;
            }
            end = std::min(end, prev->first);
            next = prev;
        }
    }
    return true;
}

}  // namespace compact

// Precondition for q >= 2: the exact same envelope has passed using the
// original job order, down-rounded demands and free_time_upper.
inline std::optional<WindowHit> compact_scan(const std::vector<WindowHop>& jobs,
                                              const IntervalCalendar& calendar, ScanWork& work) {
    work = {};
    if (jobs.size() < 2) return scan_windows(jobs, calendar, ScanMode::Fast, work);
    double left = jobs.front().release, right = jobs.front().deadline;
    double last = left, first = right, largest = 0;
    for (const auto& h : jobs) {
        if (!(h.release >= 0 && h.release < h.deadline && std::isfinite(h.deadline) &&
              h.demand > 0 && std::isfinite(h.demand))) return std::nullopt;
        left = std::min(left, h.release);
        right = std::max(right, h.deadline);
        last = std::max(last, h.release);
        first = std::min(first, h.deadline);
        largest = std::max(largest, h.demand);
    }
    if (left == last && first == right) return std::nullopt;
    if (jobs.size() == 2) return compact::pair(jobs, calendar, work, left, right);

    // A proper window omits at least one job. Strict ordering after rounding
    // implies strict ordering before rounding when both operands are rounded
    // to nearest and the integer multiplicity is represented exactly.
    if (jobs.size() <= (std::uint64_t{1} << 53) &&
        static_cast<double>(jobs.size() - 1) * largest <
            first - std::max(last, calendar.last_finish())) return std::nullopt;

    {
        std::array<const WindowHop*, 32> local;
        windows::Order extra;
        if (jobs.size() > local.size()) extra.resize(jobs.size());
        auto** order = extra.empty() ? local.data() : extra.data();
        work.peak_bytes = extra.capacity() * sizeof(*order);
        std::size_t count = 0;
        for (const auto& h : jobs) {
            if (h.release != left || h.deadline != right) order[count++] = &h;
        }
        if (compact::fits(order, count, calendar, left, right, work)) return std::nullopt;
    }

    ScanWork fallback;
    const auto hit = scan_windows(jobs, calendar, ScanMode::Fast, fallback);
    work.windows = fallback.windows;
    work.queries += fallback.queries;
    work.ambiguous = fallback.ambiguous;
    work.peak_bytes = std::max(work.peak_bytes, fallback.peak_bytes);
    return hit;
}

}  // namespace hcds::detail
