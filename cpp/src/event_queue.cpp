#include "hcds/event_queue.h"
#include "simulation_time.h"

#include <limits>
#include <stdexcept>
#include <tuple>

namespace hcds {

bool EventQueue::Later::operator()(const Event& a, const Event& b) const {
    return std::tie(a.event_time_s, a.sequence_id) > std::tie(b.event_time_s, b.sequence_id);
}//事件时间越早，优先级越高

void EventQueue::push(double time, Completion completion) {
    detail::validate_time(time);
    if (next_sequence_ == std::numeric_limits<std::uint64_t>::max()) {
        throw std::overflow_error("event sequence exhausted");
    }
    pending_.push({time, next_sequence_, completion});
    ++next_sequence_;
}//添加事件

double EventQueue::next_time() const {
    if (empty()) {
        throw std::out_of_range("empty event queue");
    }
    return pending_.top().event_time_s;
}//返回下一个事件的时间

Event EventQueue::pop() {
    if (empty()) {
        throw std::out_of_range("empty event queue");//事件队列为空
    }
    const auto event = pending_.top();//取出队首事件
    pending_.pop();//删除队首事件
    return event;
}//返回下一个事件

}  // namespace hcds
