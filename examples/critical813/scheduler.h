#pragma once
#include "projection813.h"

namespace hcds::look::critical {
using namespace adaptive;
using Bank=std::array<Projection,Count>;
enum class Guard { Critical, Off, Any, Always };
std::size_t protect(std::size_t,const Projection&,double best,double single,Guard);
std::size_t choose(const std::array<seven::Audit,Count>&,const Bank&,Guard);
seven::Answer schedule(const Dag&,const ProcessorSet&,const NetworkTopology&,
                       const StaticCommunicationCosts&,bool prune,
                       const std::array<Plan,6>* reference=nullptr);
} // namespace hcds::look::critical
