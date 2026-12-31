#pragma once

#include "hcds/tca_heft_scheduler.h"

#include <optional>

namespace hcds {

// 依次累加。Ordered 仅预计算路径和下界、调整枚举次序，全部完整试排。
enum class PruningLevel {
    Disabled, Ordered, NoQueue, Capacity, SlotDeadline,
    // 下列各组都直接使用计算槽截止。Propagate 系列另传递上游旧日历。
    Tight, Suffix, Limited, Fast, Propagate, PropagateFast, Exhaustive, PropagateExhaustive,
    // Step 8.5：始终先做原下界，再决定是否支付单包络与子窗的检查成本。
    Single, Multi, Pressure, Predict, Always, Never, Reverse, Random, Shadow,
    // Step 8.6 仅用于归因。Packed 保留多窗准备但不扫描，Relax 仅降低一级的样本门槛。
    Packed, Relax
};
enum class Screening {
    Evaluated, ZeroFallback, NumericFallback, LowerBound, Capacity, SlotDeadline, BeforeRoute, Partial
};

struct PruningCounts {
    std::size_t feasible = 0;
    std::size_t evaluated = 0;  // 包含下列两种回退
    std::size_t zero_fallback = 0;
    std::size_t numeric_fallback = 0;
    std::size_t by_lower_bound = 0;
    std::size_t by_capacity = 0;
    std::size_t by_slot = 0;
    std::size_t by_pre = 0, by_stop = 0, unsafe = 0;
};

struct CapacityProof {
    LinkId link;
    double latest_start_upper_s;
    double window_start_s, window_end_s;
    double demand_lower_s, available_upper_s;
};

// 只在请求审计时保留。incumbent 是查看该候选之前的已知最佳 EFT。
struct ScreeningRecord {
    TaskId task;
    ProcessorId processor;
    Screening action;
    double lower_bound_s;
    std::optional<double> incumbent_s;
    std::optional<CapacityProof> proof{};
    // 记录实际到达的最后一级，便于区分通过、判败和中途数值回退。
    // 0 未进入，1 下界，2 容量（新组直接紧窗），3 原版检查槽截止，4 原版紧窗。
    unsigned checks = 0;
    double initial_s = 0;
    bool certified = false;
    std::size_t processed_hops = 0;
    double partial_ready_s = 0, partial_bound_s = 0;
    // -1 表示未到达。Shadow 记录与 Multi 相同的虚拟判败，实际保留全部试排。
    int bin1 = -1, bin2 = -1;
    bool on1 = false, on2 = false;
    bool subwindow = false;  // Capacity 的子集，只在包络通过、子窗严格过载时为真
};

struct SpTcaHeftResult {
    TcaHeftResult schedule;  // 是否保留 trials 与是否记录筛选审计相互独立
    PruningCounts counts;
    std::vector<ScreeningRecord> audit;
};

class SpTcaHeftScheduler {
public:
    SpTcaHeftResult schedule(const Dag&, const ProcessorSet&, const NetworkTopology&,
                             const StaticCommunicationCosts&,
                             PruningLevel level = PruningLevel::SlotDeadline,
                             bool record_audit = false, PlanningOptions options = {}) const;
};

// 以忽略通信的插空下界排序，再逐个应用原 capacity。两项排除可独立关闭。
class FrontierScheduler {
public:
    SpTcaHeftResult schedule(const Dag&, const ProcessorSet&, const NetworkTopology&,
                             const StaticCommunicationCosts&, bool before_route, bool early_stop,
                             bool record_audit = false, PlanningOptions options = {}) const;
};

}  // namespace hcds
