#pragma once

#include "hcds/tca_heft_scheduler.h"

#include <optional>
#include <vector>

namespace hcds {

// SharedOnly 只在消融中放宽反转筛选，其余四个对照和 Joint 共用原触发条件。
enum class PlacementRule { Disabled, Joint, XOnly, JoinOnly, PlannedOrder, IgnoreSlots, SharedOnly };

enum class PlacementReason {
    NotSingleInputExit, NotOneHop, NoContention, MultipleCompetitors, NotExitJoin,
    EqualRequest, NoReversal, LocalInfeasible, SlotConflict, TimeOverflow,
    Tie, NoGain, Moved
};

struct CompletionEstimate {
    double join_s, x_s;
};

struct PlacementOption {
    ProcessorTrial trial;  // Full 原始试排。只有这一行能进入正式计算日历。
    CompletionEstimate planned, corrected, without_slots;
    double score;
};

struct PlacementComparison {
    TaskId producer_x, producer_join, join;
    double request_x_s, request_join_s, other_finish_s;
    HopRecord planned_x, planned_join;
    HopRecord corrected_x, corrected_join;  // 默认案。改放后 X 本地交付，J 保持原预约。
    PlacementOption keep, local;
};

struct PlacementDecision {
    TaskId task;
    ProcessorId default_processor;
    PlacementReason reason;
    std::size_t projections = 0;
    std::optional<PlacementComparison> comparison{};
};

struct JointPlacementResult {
    TcaHeftResult schedule;
    std::vector<PlacementDecision> decisions;  // 按放置顺序，Disabled 为空
};

class JointPlacementScheduler {
public:
    JointPlacementResult schedule(const Dag&, const ProcessorSet&, const NetworkTopology&,
                                  const StaticCommunicationCosts&,
                                  PlacementRule rule = PlacementRule::Joint) const;
};

// 仅用于同前缀诊断。在原 Full 的指定一步强制采用已验证可行的本地案，
// 其余步骤始终执行 Full。若该步没有可比的两案则报错。无模拟反馈。
TcaHeftResult local_placement_control(const Dag&, const ProcessorSet&, const NetworkTopology&,
                                     const StaticCommunicationCosts&, TaskId task);

}  // namespace hcds
