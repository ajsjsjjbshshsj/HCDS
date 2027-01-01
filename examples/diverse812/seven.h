#pragma once
#include "risk.h"

namespace hcds::look::seven {
using namespace adaptive;
enum class Mode { Complete, Slot, Prefix, Both, Suffix, Open, OpenSuffix };
struct Audit {
    std::size_t tasks=0,trials=0,probes=0,excluded=0;
    int stop=0;  // 1 = committed maximum, 2 = descendant deadline
    TaskId last=0;
    double planned=0,risk=0,score=0,incumbent=0,finish=0,limit=0;
};
struct Answer {
    SimulationPlan plan;
    std::array<Audit,Count> rounds{};
    std::size_t winner=Serial;
    bool enabled=false;
};
double score(double planned,double risk,bool open);
std::size_t choose(const std::array<Audit,Count>&,bool open,bool with_serial=true,bool with_wave=true);
std::vector<double> deadlines(const Dag&,const std::vector<TaskId>&,
                              const std::vector<double>& fastest,double incumbent);
Answer schedule(const Dag&,const ProcessorSet&,const NetworkTopology&,const StaticCommunicationCosts&,
                Mode,const std::array<Plan,6>* reference=nullptr);
} // namespace hcds::look::seven
