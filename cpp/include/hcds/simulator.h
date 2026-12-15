#pragma once

#include "hcds/dag.h"
#include "hcds/simulation_types.h"

namespace hcds {

class Simulator {
public:
    SimulationResult run(const Dag& dag, const ProcessorSet& processors,
                         const NetworkTopology& topology, const SimulationPlan& plan) const;
};

}  // namespace hcds
