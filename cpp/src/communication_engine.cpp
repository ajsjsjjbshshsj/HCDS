#include "communication_engine.h"
#include "simulation_time.h"

#include <algorithm>
#include <stdexcept>
#include <string>
#include <tuple>
#include <utility>

namespace hcds::detail {

CommunicationEngine::CommunicationEngine(const Dag& dag, const ProcessorSet& processors,
                                         const NetworkTopology& topology, const SimulationPlan& plan,
                                         SimulationResult& result)
    : topology_(topology), result_(result), reservations_(topology.link_count()),
      outgoing_(dag.tasks().size()) {
    const auto& mapping = plan.processor_for_task;
    for (TaskId from = 0; from < outgoing_.size(); ++from) {
        auto& deliveries = outgoing_[from];
        for (const auto& edge : dag.adjacency()[from]) {
            const auto to = edge.to;
            Delivery delivery{to, std::nullopt};
            if (mapping[from] != mapping[to] && edge.data_size_bytes > 0) {
                const auto source = processors.get_processor(mapping[from]).network_node_id;
                const auto destination = processors.get_processor(mapping[to]).network_node_id;
                auto route = topology.find_route(source, destination, edge.data_size_bytes);
                if (!route) {
                    throw std::domain_error("unreachable transfer for tasks " +
                                            std::to_string(from) + " -> " + std::to_string(to));
                }
                // 不同处理器可共享端点。此时保留零跳路径，数据随生产者完成而到达。
                if (!route->links.empty()) {
                    delivery.transfer_id = result.transfers.size();
                }
                result.transfers.push_back({from, to, deliveries.size(), edge.data_size_bytes,
                                            std::move(route->nodes), std::move(route->links), {}});
            }
            deliveries.push_back(delivery);
        }
    }
}

void CommunicationEngine::producer_completed(TaskId source, std::vector<TaskId>& arrivals) {
    for (const auto& delivery : outgoing_[source]) {
        if (delivery.transfer_id) {
            const auto id = *delivery.transfer_id;
            requests_.push_back({id, 0, result_.transfers[id].route_links.front()});
        } else {
            arrivals.push_back(delivery.destination);
        }
    }
}

void CommunicationEngine::hop_completed(const HopComplete& hop, std::vector<TaskId>& arrivals) {
    const auto& transfer = result_.transfers.at(hop.transfer_id);
    const auto next = hop.hop_index + 1;
    if (next == transfer.route_links.size()) {
        arrivals.push_back(transfer.destination_task_id);
    } else {
        requests_.push_back({hop.transfer_id, next, transfer.route_links.at(next)});
    }
}

void CommunicationEngine::reserve_batch(double now, EventQueue& events) {
    // 首跳与中继请求一起排序，不能让事件的入队顺序决定链路归属。
    const auto key = [&](const HopComplete& hop) {
        const auto& transfer = result_.transfers[hop.transfer_id];
        return std::tie(transfer.source_task_id, transfer.destination_task_id,
                        transfer.dependency_order, hop.hop_index, hop.link_id);
    };
    std::sort(requests_.begin(), requests_.end(),
              [&](const auto& a, const auto& b) { return key(a) < key(b); });
    for (const auto& request : requests_) {
        auto& transfer = result_.transfers[request.transfer_id];
        const auto& link = topology_.get_link(request.link_id);
        const double service = link.service_time_s(transfer.data_size_bytes);
        const auto hop = reservations_.reserve(link.id, now, service);
        transfer.hops.push_back(hop);
        auto& total = result_.total_communication_service_time_s;
        total = add_time(total, service);
        result_.total_link_wait_time_s = add_time(result_.total_link_wait_time_s, hop.waiting_time_s);
        events.push(hop.finish_time_s, request);
    }
    requests_.clear();
}

}  // namespace hcds::detail
