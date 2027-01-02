#pragma once
#include <stdexcept>
#include "../repair814/repair.h"

namespace hcds::look::bounds {
using namespace adaptive;
struct Options {
    bool probe=false,join=false,seal=false,once=false;
};
struct Evidence {
    double path=0,load=0,slot=0,fan=0,watermark=0,lower=0;
    std::size_t sweeps=0,checks=0,early=0,saturated=0;
};
using Proofs=std::array<Evidence,Count>;
constexpr std::size_t variants=9;
inline Options options(std::size_t k) {
    if (k==8) return {true,true,false,true};
    if (k>=variants) throw std::invalid_argument("unknown variant");
    return {bool(k&1),bool(k&2),bool(k&4),false};
}
struct Evaluation {double time; bool stopped;};
Evaluation evaluate(const Dag&,const ProcessorSet&,const NetworkTopology&,const TcaHeftResult&,
                    double upper,Options,Evidence&);
seven::Answer schedule(const Dag&,const ProcessorSet&,const NetworkTopology&,
                       const StaticCommunicationCosts&,Options,
                       const std::array<Plan,6>* reference=nullptr,Proofs* proof=nullptr);
} // namespace hcds::look::bounds
