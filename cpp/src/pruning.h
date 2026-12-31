#pragma once

#include "hcds/interval_calendar.h"
#include "hcds/sp_tca_heft_scheduler.h"
#include "placement_trial.h"
#include "planning_routes.h"

namespace hcds::detail {

struct RoutedInput {
    Route route;
    double release, bytes;
};

struct BoundedPosition {
    ProcessorId processor;
    double duration;
    double lower = 0;
    std::vector<RoutedInput> inputs{};
    Screening fallback = Screening::Evaluated;
    bool verify_unreachable = false;
};

// 本次调度私有。每次检查只初始化和访问本候选使用的有向链路。
class PruningPass {
public:
    PruningPass(PruningLevel level, bool audit, std::size_t link_count);

    std::vector<BoundedPosition> prepare(
        const Task& task, const std::vector<Input>& inputs, const ProcessorSet& ps,
        PlanningRoutes& routes, const TcaHeftResult& prefix,
        const std::vector<IntervalCalendar>& slots) const;

    static std::optional<BoundedPosition> prepare_one(
        ProcessorId, double duration, const std::vector<Input>& inputs, const ProcessorSet& ps,
        PlanningRoutes& routes, const TcaHeftResult& prefix, const IntervalCalendar& slot,
        bool nearest);

    void record(const ScreeningRecord&);
    ScreeningRecord screen(TaskId task, const BoundedPosition&, std::optional<double> incumbent,
                   const NetworkTopology&, const IntervalCalendar& slot,
                   const std::vector<IntervalCalendar>& links);

    PruningCounts counts;
    std::vector<ScreeningRecord> audit;

private:
    struct Window {
        double begin, end, demand;
    };
    Screening check_capacity(
        const BoundedPosition&, double deadline, double rounding,
        const NetworkTopology&, const std::vector<IntervalCalendar>& links,
        Screening cut, std::optional<CapacityProof>& proof);

    PruningLevel level_;
    bool record_;
    std::vector<Window> windows_;
    std::vector<LinkId> touched_;
    std::vector<double> releases_;
};

}  // namespace hcds::detail
