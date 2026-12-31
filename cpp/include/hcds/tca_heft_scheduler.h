#pragma once

#include "hcds/dag.h"
#include "hcds/network_topology.h"
#include "hcds/processor_set.h"
#include "hcds/scheduling_cost.h"
#include "hcds/simulation_types.h"

#include <cstdint>
#include <vector>

namespace hcds {

struct ProcessorTrial {
    ProcessorId processor_id;
    double data_ready_time_s;
    double start_time_s;
    double finish_time_s;
};

// 单次规划的可选审计。trial_hops 含中止前已执行的 partial_hops。
struct PlanningWork {
    std::size_t queries = 0, searches = 0, hits = 0, entries = 0;
    std::size_t prepared_hops = 0, trial_hops = 0, partial_hops = 0;
    std::uint64_t cache_build_ns = 0;
    // Step 8.4 单列窗口工作量。queries 仍表示路径查询。
    std::size_t subwindow = 0, envelopes = 0, windows = 0, calendar_queries = 0;
    std::size_t peak_bytes = 0, ambiguous = 0, shared = 0, multiple = 0;
    std::size_t propagations = 0, delayed = 0;
    // 仅分项审计计时。配对 T 关闭这些内层时钟。
    std::uint64_t feature_ns = 0, decision_ns = 0, pressure_ns = 0, check_ns = 0;
};

struct PlanningOptions {
    bool keep_trials = true;
    bool cache_routes = false;
    PlanningWork* work = nullptr;  // 非拥有，每次调用清零。配对计时禁止开启。
};

struct TcaHeftResult {
    SimulationPlan plan;
    std::vector<double> upward_ranks;
    std::vector<TaskId> scheduling_order;

    // 明细模式按 TaskId 索引，每行按处理器 ID 记录完整试排，SP 省略被剪位置。
    // keep_trials=false 时整个 trials 为空，仍保留获选计划与逐跳预约。
    std::vector<std::vector<ProcessorTrial>> trials;
    std::vector<double> data_ready_times;
    std::vector<double> start_times;
    std::vector<double> finish_times;
    double predicted_makespan = 0;

    // Full 及其派生策略记录获选方案。外层为提交顺序，内层 hops 为路径顺序。
    // 只供诊断，重放只接收 plan，运行时独立申请每一跳。
    std::vector<TransferRecord> reservations;
    std::size_t completed_trials = 0;  // 两种模式均统计成功的完整试排
};

// 两个入口只用 rank_costs 计算 HEFT 顺序。具体放置均按消息大小静态选路。
class TopologyNoQueueScheduler {
public:
    TcaHeftResult schedule(const Dag& dag, const ProcessorSet& processors,
                           const NetworkTopology& topology,
                           const StaticCommunicationCosts& rank_costs) const;
};

class FullTcaHeftScheduler {
public:
    TcaHeftResult schedule(const Dag& dag, const ProcessorSet& processors,
                           const NetworkTopology& topology,
                           const StaticCommunicationCosts& rank_costs,
                           PlanningOptions options = {}) const;
};

}  // namespace hcds
