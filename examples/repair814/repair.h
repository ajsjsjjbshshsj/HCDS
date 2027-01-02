#pragma once
#include "../critical813/scheduler.h"

namespace hcds::look::repair {
using namespace adaptive;
struct Pass {
    double end=0;
    std::size_t drops=0,dirty=0;
};
struct Prediction {
    double end=0;
    std::size_t sweeps=0,hops=0;
    bool stable=false;
};
using History=std::vector<Pass>;
Prediction predict(const Dag&,const ProcessorSet&,const NetworkTopology&,
                   const TcaHeftResult&,History* log=nullptr);

enum class Mode { All, Slot, Stop, Floor };
struct Witness {
    double path=0,load=0;
    std::size_t sweeps=0;
};
using Proofs=std::array<Witness,Count>;
double volume(double accumulated,double duration,double incumbent);
seven::Answer schedule(const Dag&,const ProcessorSet&,const NetworkTopology&,
                       const StaticCommunicationCosts&,Mode,
                       const std::array<Plan,6>* reference=nullptr,Proofs* proof=nullptr);
} // namespace hcds::look::repair
