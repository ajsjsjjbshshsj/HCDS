#include "hcds/interval_calendar.h"
#include "test_support.h"

#include <exception>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <utility>

using namespace hcds;
using namespace test;

int main() try {
    using Slot = std::pair<double, double>;
    IntervalCalendar calendar;
    check(calendar.find_earliest(1, 2) == Slot{1, 3}, "empty calendar");
    calendar.insert(6, 9);
    calendar.insert(0, 2);
    calendar.insert(12, 15);
    const auto original = calendar;
    check(calendar.find_earliest(3, 3) == Slot{3, 6}, "finish at next start");
    check(calendar.find_earliest(3, 4) == Slot{15, 19}, "skip two short gaps");
    check(calendar.find_earliest(8, 2) == Slot{9, 11}, "ready inside reservation");
    check(calendar.find_earliest(10, 5) == Slot{15, 20}, "append after last");
    check(calendar.find_earliest(2, 4) == Slot{2, 6}, "exact gap");
    check(calendar.find_earliest(7, 0) == Slot{9, 9}, "zero work waits for slot");
    check(calendar.find_earliest(3, 0) == Slot{3, 3}, "zero work in gap");
    check(calendar.find_earliest(3, 3) == Slot{3, 6}, "queries do not reserve");

    rejects<std::invalid_argument>([&] { calendar.insert(1, 5); }, "previous overlap");
    rejects<std::invalid_argument>([&] { calendar.insert(4, 7); }, "next overlap");
    rejects<std::invalid_argument>([&] { calendar.insert(6, 7); }, "duplicate start");
    rejects<std::invalid_argument>([&] { calendar.insert(5, 3); }, "reversed");
    calendar.insert(7, 7);
    calendar.insert(3, 3);
    check(calendar.find_earliest(2, 4) == Slot{2, 6}, "empty or rejected inserts leave gap");
    calendar.insert(2, 6);
    calendar.insert(9, 12);
    calendar.insert(16, 20);
    check(calendar.find_earliest(0, 0) == Slot{15, 15}, "adjacent busy intervals");
    check(calendar.find_earliest(0, 2) == Slot{20, 22}, "committed reservations");

    for (double bad : invalid_nonnegative) {
        rejects<std::invalid_argument>([&] { calendar.insert(bad, bad); }, "invalid insertion");
        rejects<std::invalid_argument>([&] { original.find_earliest(bad, 0); }, "invalid ready");
        rejects<std::invalid_argument>([&] { original.find_earliest(0, bad); }, "invalid duration");
    }
    const double large = std::numeric_limits<double>::max();
    rejects<std::overflow_error>([&] { original.find_earliest(large, large); }, "overflow");
    rejects<std::overflow_error>([&] { original.find_earliest(large, 1); }, "lost duration");
    const auto [start, finish] = original.find_earliest(3, 4);
    std::cout << "Earliest slot: [" << start << ", " << finish << ")\n";
} catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
}
