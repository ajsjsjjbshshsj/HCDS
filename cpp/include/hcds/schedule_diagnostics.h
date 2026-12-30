#pragma once

#include "hcds/tca_heft_scheduler.h"

#include <optional>
#include <vector>

namespace hcds {

struct HopTiming {
    double request_s, start_s, finish_s, wait_s;
    std::optional<std::size_t> service_index{};  // 本链路正时长区间的顺序
};

struct HopComparison {
    TaskId source, destination;
    std::size_t dependency_order, hop_index;
    LinkId link;
    double bytes;
    std::size_t round;
    HopTiming replay;
    std::optional<HopTiming> planned{};
    std::optional<std::size_t> commit_index{};
    std::size_t request_index = 0;  // 全局，按时刻、轮次和批内键
    bool on_finish_chain = false;
};

struct InputImpact {
    TaskId source, destination;
    std::size_t dependency_order;
    double arrival_s;
    double wait_s;
    double other_latest_s = 0;
    double slot_release_s = 0;
    double exposed_wait_s = 0;
    bool on_finish_chain = false;
    std::optional<double> planned_arrival_s{};
};

// 记录每条链路首次发生交换的两跳，下标指向 ScheduleDiagnostics::hops。
struct ServiceReversal {
    LinkId link;
    std::size_t planned_first, replay_first;
};

struct ScheduleDiagnostics {
    std::vector<HopComparison> hops;
    std::vector<InputImpact> inputs;
    std::vector<ServiceReversal> reversals;
    std::vector<bool> tasks_on_finish_chain;
};

// 只接受同一输入、同一固定槽序的结果。无预约的对照只分析重放。
ScheduleDiagnostics diagnose_full(const Dag&, const ProcessorSet&, const NetworkTopology&,
                                  const TcaHeftResult&, const SimulationResult&);
ScheduleDiagnostics diagnose_replay(const Dag&, const ProcessorSet&, const NetworkTopology&,
                                    const SimulationPlan&, const SimulationResult&);

}  // namespace hcds
