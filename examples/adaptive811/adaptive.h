#pragma once
#include "../order810/order.h"
#include <array>

namespace hcds::look::adaptive {
enum class Gate { Open, Fixed, Constant, Pressure };
enum class Engine { Plain, Cache, Cut, Fast };
enum Round : std::size_t { Full, Topo, Wave, RankQ, TopoQ, WaveQ, Serial, Count };
struct RoundStats {
    double planned=0, exposure=0, service=0, margin=0, score=0, incumbent=0;
    std::size_t tasks=0, trials=0, probes=0, excluded=0;
    bool stopped=false;
};
struct Batch {
    std::array<RoundStats,Count> logs{};
    std::size_t best=Full;
    SimulationPlan plan;
    bool certified=false;
};
struct SerialPlan {
    SimulationPlan plan;
    double time=0;
};
SerialPlan serial(const Dag&,const ProcessorSet&);
double premium(double forecast,double exposure,double service,Gate);
bool certified(const Dag&,const ProcessorSet&,const NetworkTopology&);
Batch describe(const std::array<Plan,6>&,double serial_time);
Batch solve(const Dag&,const ProcessorSet&,const NetworkTopology&,const StaticCommunicationCosts&,
            Engine,const std::array<Plan,6>* reference=nullptr);
std::size_t select(const Batch&,Gate,bool include_serial,bool include_wave);
} // namespace hcds::look::adaptive
