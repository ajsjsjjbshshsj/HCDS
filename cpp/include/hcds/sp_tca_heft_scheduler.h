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
};

struct SpTcaHeftResult {
    TcaHeftResult schedule;  // trials 只含真实完成的试排，按处理器 ID 排序
    PruningCounts counts;
    std::vector<ScreeningRecord> audit;
};

class SpTcaHeftScheduler {
public:
    SpTcaHeftResult schedule(const Dag&, const ProcessorSet&, const NetworkTopology&,
                             const StaticCommunicationCosts&,
                             PruningLevel level = PruningLevel::SlotDeadline,
                             bool record_audit = false) const;
};

}  // namespace hcds
