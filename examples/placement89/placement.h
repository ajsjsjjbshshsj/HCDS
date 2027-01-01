#pragma once

#include "placement_trial.h"
#include "hcds/interval_calendar.h"
#include <string>

namespace hcds::quality {
using Inputs = std::vector<std::vector<detail::Input>>;

struct Projection {
    std::vector<double> start, end;
    double q = 0;
};
struct Risk {
    double finish = 0;
    std::size_t pinned = 0;
};
struct Policy {
    bool wide = false;
    bool risk = false;
    PlacementRule score = PlacementRule::Joint;
};
struct Decision {
    TaskId x, join;
    ProcessorId keep, move;
    bool extended;
    double x0, x1, j0, j1, q0, q1;
    Risk r0{}, r1{};
    double s0 = 0, s1 = 0;
    bool moved() const { return s1 < s0; }
};
struct Result {
    TcaHeftResult plan;
    std::vector<Decision> decisions;
    std::size_t projections = 0, rejected = 0;
};

// Analysis uses only current prefix, known static inputs and a private trial.
Projection project(const Dag&, const ProcessorSet&, const NetworkTopology&, const Inputs&,
                   const TcaHeftResult&, TaskId, const ProcessorTrial&,
                   const std::vector<TransferRecord>&);
Risk slot_risk(const Dag&, const ProcessorSet&, const Inputs&, const TcaHeftResult&,
               TaskId, ProcessorId, const Projection&);
double fluid_finish(const IntervalCalendar&, std::vector<std::pair<double,double>> jobs);
Result schedule(const Dag&, const ProcessorSet&, const NetworkTopology&,
                const StaticCommunicationCosts&, Policy, bool observe_full = false,
                std::optional<TaskId> force = std::nullopt);
struct Optimistic {
    std::vector<std::vector<double>> oct;
    std::vector<double> rank;
};
Optimistic table(const Dag&, const ProcessorSet&, const StaticCommunicationCosts&);
SimulationPlan peft(const Dag&, const ProcessorSet&, const StaticCommunicationCosts&);
} // namespace hcds::quality
