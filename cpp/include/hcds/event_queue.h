#pragma once

#include "hcds/processor_set.h"

#include <cstdint>
#include <queue>
#include <variant>
#include <vector>

namespace hcds {

struct ComputeComplete {
    TaskId task_id;
    ProcessorId processor_id;
};

struct HopComplete {
    std::size_t transfer_id;
    std::size_t hop_index;
    LinkId link_id;
};

using Completion = std::variant<ComputeComplete, HopComplete>;

struct Event {
    double event_time_s;
    std::uint64_t sequence_id;
    Completion completion;
};

class EventQueue {
public:
    void push(double event_time_s, Completion completion);
    bool empty() const { return pending_.empty(); }
    double next_time() const;
    Event pop();

private:
    struct Later {
        bool operator()(const Event& a, const Event& b) const;
    };
    std::priority_queue<Event, std::vector<Event>, Later> pending_;
    std::uint64_t next_sequence_ = 0;
};

}  // namespace hcds
