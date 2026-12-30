#pragma once

#include "hcds/tca_heft_scheduler.h"

#include <optional>

namespace hcds {

// 依次累加。Ordered 仅预计算路径和下界、调整枚举次序，全部完整试排。
enum class PruningLevel { Disabled, Ordered, NoQueue, Capacity, SlotDeadline };
enum class Screening { Evaluated, ZeroFallback, NumericFallback, LowerBound, Capacity, SlotDeadline };

struct PruningCounts {
    std::size_t feasible = 0;
    std::size_t evaluated = 0;  // 包含下列两种回退
    std::size_t zero_fallback = 0;
    std::size_t numeric_fallback = 0;
    std::size_t by_lower_bound = 0;
    std::size_t by_capacity = 0;
    std::size_t by_slot = 0;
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
    // 0 未进入，1 下界，2 松窗，3 检查槽截止，4 紧窗。
    unsigned checks = 0;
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

}  // namespace hcds
