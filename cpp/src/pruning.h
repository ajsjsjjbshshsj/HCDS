#pragma once

#include "hcds/interval_calendar.h"
#include "hcds/sp_tca_heft_scheduler.h"
#include "placement_trial.h"
#include "planning_routes.h"
#include "window_scan.h"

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
    PruningPass(PruningLevel level, bool audit, std::size_t link_count, PlanningWork* work = nullptr);

    std::vector<BoundedPosition> prepare(
        const Task& task, const std::vector<Input>& inputs, const ProcessorSet& ps,
        PlanningRoutes& routes, const TcaHeftResult& prefix,
        const std::vector<IntervalCalendar>& slots) const;

    static std::optional<BoundedPosition> prepare_one(
        ProcessorId, double duration, const std::vector<Input>& inputs, const ProcessorSet& ps,
        PlanningRoutes& routes, const TcaHeftResult& prefix, const IntervalCalendar& slot,
        bool nearest);

    bool shadow() const { return level_ == PruningLevel::Shadow; }
    // 校准使用与 Always 相同的特征与决策开销，单独测量第一级。
    void calibrate_envelope_only() { scan_.reset(); }
    std::size_t bucket_bytes() const { return storage_bytes_; }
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
    template<bool Direct>
    Screening check_capacity(
        const BoundedPosition&, double deadline, double rounding,
        const NetworkTopology&, const std::vector<IntervalCalendar>& links,
        Screening cut, ScreeningRecord& row);
    Screening check_subwindows(double deadline, const std::vector<IntervalCalendar>& links,
                               ScreeningRecord& row);

    bool gate(int stage, int bin, bool pressure);
    std::vector<unsigned char> marks_;
    std::uint32_t random_state_ = 8506100;
    PruningLevel level_;
    bool record_;
    std::vector<Window> windows_;
    std::vector<LinkId> touched_;
    std::vector<double> releases_;
    PlanningWork* work_;
    std::optional<ScanMode> scan_;
    bool propagate_;
    std::vector<std::vector<WindowHop>> jobs_;
    std::size_t storage_bytes_ = 0;
};

// 同前缀校准专用。与正式调度共用试排代码，丢弃临时日历，不允许提交。
double probe_trial(const Task&, const std::vector<Input>&, const ProcessorSet&, PlanningRoutes&,
                   const TcaHeftResult&, const IntervalCalendar&,
                   const std::vector<IntervalCalendar>&, BoundedPosition&);

}  // namespace hcds::detail
