#pragma once
#include "../diverse812/seven.h"

namespace hcds::look::critical {
struct Projection {
    double end=0;
    std::size_t inversions=0,critical=0,slot_edges=0;
};
enum class View { Complete, NoSlot, NoLink, Local };
Projection project(const Dag&,const ProcessorSet&,const NetworkTopology&,
                   const TcaHeftResult&,View view=View::Complete);
} // namespace hcds::look::critical
