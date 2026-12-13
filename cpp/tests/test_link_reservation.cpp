#include "hcds/link_reservation_table.h"
#include "test_support.h"

using namespace hcds;
using namespace test;

int main() try {
    for (int run = 0; run < 5; ++run) {
        LinkReservationTable table(2);
        const auto future = table.reserve(0, 10, 2);
        check(future.start_time_s == 10 && future.finish_time_s == 12, "future");
        check(table.reserve(0, 2, 3).start_time_s == 2, "insert before future");
        const auto zero = table.reserve(0, 3, 0);
        check(zero.start_time_s == 3 && zero.finish_time_s == 3 && zero.waiting_time_s == 0,
              "zero duration inside a busy interval");
        const auto other = table.reserve(1, 2, 4);
        check(other.link_id == 1 && other.start_time_s == 2, "parallel links");
        const auto large = table.reserve(0, 2, 6);
        check(large.start_time_s == 12 && large.finish_time_s == 18 && large.waiting_time_s == 10,
              "must skip both conflicts");
        const auto fit = table.reserve(0, 2, 5);
        check(fit.start_time_s == 5 && fit.finish_time_s == 10 && fit.waiting_time_s == 3,
              "exact fit between immutable intervals");
        check(table.reserve(0, 2, 1).start_time_s == 18, "exclusive intervals");
    }
    LinkReservationTable table(1);
    const double huge = std::numeric_limits<double>::max();
    rejects<std::overflow_error>([&] { table.reserve(0, huge, huge); }, "overflow");
    rejects<std::overflow_error>([&] { table.reserve(0, 1e20, 1); }, "lost duration");
    for (double bad : invalid_nonnegative) {
        rejects<std::invalid_argument>([&] { table.reserve(0, bad, 0); }, "bad start");
        rejects<std::invalid_argument>([&] { table.reserve(0, 0, bad); }, "bad service");
    }
    rejects<std::out_of_range>([&] { table.reserve(1, 0, 0); }, "missing link");
    table.reserve(0, 0, huge);
    rejects<std::overflow_error>([&] { table.reserve(0, 0, huge); }, "overflow after waiting");
} catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
}
