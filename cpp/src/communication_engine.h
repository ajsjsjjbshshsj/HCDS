#pragma once

#include "hcds/dag.h"
#include "hcds/event_queue.h"
#include "hcds/link_reservation_table.h"

#include <optional>
#include <vector>

namespace hcds::detail {

// 每次 run 独立创建，构造时只验证并缓存静态路径，不预约资源。
class CommunicationEngine {
public:
    CommunicationEngine(const NetworkTopology& topology, SimulationResult& result);
    void submit_transfer(TransferRecord transfer);
    CommunicationEngine(const Dag& dag, const ProcessorSet& processors,
                        const NetworkTopology& topology, const SimulationPlan& plan,
                        SimulationResult& result);

    void producer_completed(TaskId source, std::vector<TaskId>& arrivals);
    void hop_completed(const HopComplete& hop, std::vector<TaskId>& arrivals);
    void reserve_batch(double now, EventQueue& events);

private:
    const NetworkTopology& topology_;
    SimulationResult& result_;
    LinkReservationTable reservations_;

    struct Delivery {
        TaskId destination;
        std::optional<std::size_t> transfer_id;  // 无网络跳时直接交付。
    };
    std::vector<std::vector<Delivery>> outgoing_;
    std::vector<HopComplete> requests_;
    std::optional<double> last_batch_time_;
    std::size_t round_ = 0;
};

}  // namespace hcds::detail
