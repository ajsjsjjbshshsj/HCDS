#pragma once
#include "../bounds815/bounds.h"

namespace hcds::look::gates {
using namespace adaptive;

enum class Rule { Off, On, Auto };
struct Policy {Rule j,s;};
constexpr std::array<Policy,9> grid{{
    {Rule::Off,Rule::Off},{Rule::On,Rule::Off},{Rule::Auto,Rule::Off},
    {Rule::Off,Rule::On},{Rule::On,Rule::On},{Rule::Auto,Rule::On},
    {Rule::Off,Rule::Auto},{Rule::On,Rule::Auto},{Rule::Auto,Rule::Auto}
}};
struct Decision {
    bool join=false,eligible_s=false,seal=false;
    std::size_t inspected=0;
};
struct Record {
    std::size_t branches=0;
    std::array<Decision,Count> gate{};
    bounds::Proofs proof{};
};

bool use_join(std::size_t branches,std::size_t n,double incumbent,double serial);
bool use_seal(double incumbent,const TcaHeftResult& plan,std::size_t& inspected);
seven::Answer schedule(const Dag&,const ProcessorSet&,const NetworkTopology&,
                       const StaticCommunicationCosts&,Policy,
                       const std::array<Plan,6>* reference=nullptr,Record* record=nullptr);
} // namespace hcds::look::gates
