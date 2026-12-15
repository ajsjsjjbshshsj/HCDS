#include "hcds/event_queue.h"
#include "simulation_time.h"

#include <limits>
#include <stdexcept>
#include <tuple>

namespace hcds {

bool EventQueue::Later::operator()(const Event& a, const Event& b) const {
    return std::tie(a.event_time_s, a.sequence_id) > std::tie(b.event_time_s, b.sequence_id);
}

void EventQueue::push(double time, Completion completion) {
    detail::validate_time(time);
    if (next_sequence_ == std::numeric_limits<std::uint64_t>::max()) {
        throw std::overflow_error("event sequence exhausted");
    }
    pending_.push({time, next_sequence_, completion});
    ++next_sequence_;
}

double EventQueue::next_time() const {
    if (empty()) {
        throw std::out_of_range("empty event queue");
    }
    return pending_.top().event_time_s;
}

Event EventQueue::pop() {
    if (empty()) {
        throw std::out_of_range("empty event queue");
    }
    const auto event = pending_.top();
    pending_.pop();
    return event;
}

}  // namespace hcds
