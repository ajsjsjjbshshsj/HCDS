#include "hcds/event_queue.h"
#include "test_support.h"

using namespace hcds;
using namespace test;

int main() try {
    for (int run = 0; run < 10; ++run) {
        EventQueue queue;
        for (double bad : invalid_nonnegative) {
            rejects<std::invalid_argument>([&] { queue.push(bad, ComputeComplete{0, 1}); },
                                           "invalid event time");
        }
        queue.push(2, ComputeComplete{1, 2});
        queue.push(1, HopComplete{3, 0, 4});
        queue.push(1, ComputeComplete{0, 1});
        queue.push(0, ComputeComplete{2, 3});
        check(queue.next_time() == 0 && queue.pop().sequence_id == 3, "first event");
        const auto first = queue.pop();
        check(first.event_time_s == 1 && first.sequence_id == 1 &&
              std::get<HopComplete>(first.completion).link_id == 4, "hop tie");
        queue.push(1, HopComplete{1, 0, 2});
        check(queue.pop().sequence_id == 2 && queue.pop().sequence_id == 4, "stable ties");
        check(queue.next_time() == 2 && queue.pop().sequence_id == 0 && queue.empty(), "last");
        queue.push(std::nextafter(1.0, 2.0), ComputeComplete{0, 1});
        queue.push(1, ComputeComplete{1, 2});
        check(queue.pop().event_time_s == 1 && queue.pop().event_time_s > 1,
              "distinct adjacent timestamps");
        rejects<std::out_of_range>([&] { queue.pop(); }, "empty queue");
    }
} catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
}
