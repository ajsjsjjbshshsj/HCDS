#include "window_scan.h"
#include "test_support.h"

#include <random>

namespace {
using hcds::IntervalCalendar;
using namespace hcds::detail;
using test::check;
using Jobs = std::vector<WindowHop>;

void examples() {
    ScanWork work;
    const Jobs common{{1, 10, 1, 0, 0}, {7, 10, 2, 1, 0}, {7, 10, 2, 2, 0}};
    for (auto mode : {ScanMode::Suffix, ScanMode::Limited, ScanMode::Fast, ScanMode::Exhaustive}) {
        auto hit = scan_windows(common, {}, mode, work);
        check(hit && hit->begin == 7 && hit->end == 10 && hit->demand <= 4 &&
              hit->demand > hit->available && hit->available >= 3, "missing local overload");
        auto tie = common;
        tie.back().demand = 1;
        check(!scan_windows(tie, {}, mode, work) && work.windows == 2, "must keep tie");
        check(!scan_windows({}, {}, mode, work) && !work.queries && !work.peak_bytes,
              "audit counters leaked");
    }
    const Jobs mixed{{1, 8, 1, 0, 0}, {3, 6, 2, 1, 0}, {3, 6, 2, 2, 0}};
    check(!scan_windows(mixed, {}, ScanMode::Suffix, work) && work.windows == 0, "not common");
    const auto hit = scan_windows(mixed, {}, ScanMode::Fast, work);
    check(hit && hit->begin == 3 && hit->end == 6 && work.windows == 1 && work.queries == 3,
          "must group equal deadlines before testing");

    const Jobs late{{0, 7, .25, 0, 0}, {1, 7, .25, 1, 0}, {2, 7, .25, 2, 0},
                    {3, 7, .25, 3, 0}, {7, 9, 1.5, 4, 0}, {7, 9, 1.5, 5, 0}};
    check(!scan_windows(late, {}, ScanMode::Limited, work) && work.windows == 4 &&
          work.queries == 4, "limited budget must omit the fifth window");
    check(scan_windows(late, {}, ScanMode::Exhaustive, work) && work.windows == 5,
          "unexpected endpoint order");
    check(scan_windows(late, {}, ScanMode::Fast, work) && work.windows == 2 &&
          !work.ambiguous, "tree missed overload beyond budget");

    IntervalCalendar old;
    old.insert(4, 6);
    check(!scan_windows({{1, 10, 5, 0, 0}}, old, ScanMode::Fast, work),
          "fragmentation alone does not imply overload");
    check(old.find_earliest(1, 5).second == 11, "fragmented gap");
    check(!scan_windows({{1, 4, 3, 0, 0}, {6, 8, 2, 1, 0}}, old, ScanMode::Fast, work),
          "touching endpoints or partial intersections");
    const auto busy = scan_windows({{0, 10, 1, 0, 0}, {4, 6, 1, 1, 0}}, old, ScanMode::Fast, work);
    check(busy && busy->available == 0, "completely reserved subwindow");
    test::rejects<std::invalid_argument>([&] { old.free_time_lower(2, 1); }, "reversed range");
    check(old.free_time_lower(2, 8) <= 4 && old.free_time_upper(2, 8) >= 4,
          "capacity must be bracketed");
}

void numerical_edges() {
    ScanWork work;
    const double b = std::ldexp(1.0, 52);
    IntervalCalendar calendar;
    calendar.insert(0, .5);
    const Jobs tie{{1, 3, .25, 0, 0}, {b + 2, b + 5, 3, 1, 0}};
    check(!scan_windows(tie, calendar, ScanMode::Fast, work) && work.ambiguous,
          "rounded prefixes can understate the exact gap");
    // First batch only ties. Full enumeration on an ambiguous root must still find [7,9).
    const Jobs later{{0, 1, 1, 0, 0}, {7, 9, 1.5, 1, 0}, {7, 9, 1.5, 2, 0}};
    auto hit = scan_windows(later, {}, ScanMode::Fast, work);
    check(hit && hit->begin == 7 && hit->end == 9 && work.ambiguous == 1,
          "ambiguous root must not mask a later overload");
    check(!scan_windows({{0, 1, up(1), 0, 0}}, {}, ScanMode::Suffix, work) &&
          work.ambiguous == 1, "neighboring float must be checked on original axis");
    for (double x : test::invalid_nonnegative) {
        check(!scan_windows({{x, 1, 2, 0, 0}}, {}, ScanMode::Fast, work), "invalid release");
        check(!scan_windows({{0, x, 2, 0, 0}}, {}, ScanMode::Fast, work), "invalid deadline");
        check(!scan_windows({{0, 1, x, 0, 0}}, {}, ScanMode::Fast, work), "invalid demand");
    }
}

// Independent integer oracle. Enumerate every integer window, including non-endpoint pairs.
void differential() {
    std::mt19937 rng(840401);
    constexpr int horizon = 16;
    for (int sample = 0; sample < 3000; ++sample) {
        const int n = 1 + static_cast<int>(rng() % 12);
        Jobs jobs;
        const double shift = sample % 3 ? 0 : std::ldexp(1.0, 52);
        for (int i = 0; i < n; ++i) {
            const int r = static_cast<int>(rng() % horizon);
            const int d = sample % 4 ? r + 1 + static_cast<int>(rng() % (horizon - r)) : horizon;
            const auto p = 1 + static_cast<int>(rng() % (d - r));
            jobs.push_back({r + shift, d + shift, double(p), std::size_t(i), 0});
        }
        IntervalCalendar old;
        bool free[horizon]{};
        for (int t = 0; t < horizon; ++t) {
            free[t] = rng() % 5 != 0;
            if (!free[t]) old.insert(t + shift, t + 1 + shift);
        }
        bool overloaded = false;
        for (int a = 0; a < horizon; ++a) {
            double available = 0;
            for (int b = a + 1; b <= horizon; ++b) {
                available += free[b - 1];
                double demand = 0;
                for (const auto& x : jobs)
                    if (x.release >= a + shift && x.deadline <= b + shift) demand += x.demand;
                if (demand > available) overloaded = true;
            }
        }
        ScanWork work;
        for (auto mode : {ScanMode::Fast, ScanMode::Exhaustive, ScanMode::Limited}) {
            const auto hit = scan_windows(jobs, old, mode, work);
            if (mode != ScanMode::Limited || sample % 4 == 0)
                check(bool(hit) == overloaded, "oracle disagrees on overload");
            if (!hit) continue;
            double demand = 0;
            for (const auto& x : jobs) {
                if (x.release >= hit->begin && x.deadline <= hit->end)
                    demand = std::nextafter(demand + x.demand, 0.0);
            }
            check(overloaded && hit->begin < hit->end && hit->demand == demand &&
                  hit->available == old.free_time_upper(hit->begin, hit->end) &&
                  demand > hit->available, "invalid overload witness");
        }
    }
}
}  // namespace

int main() try {
    examples();
    numerical_edges();
    differential();
    return 0;
} catch (const std::exception& e) {
    std::cerr << e.what() << '\n';
    return 1;
}
