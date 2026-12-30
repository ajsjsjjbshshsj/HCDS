#pragma once

#include "hcds/joint_placement.h"

namespace hcds::detail {

struct Input {
    TaskId source;
    std::size_t edge_index;
    double bytes;
};

PlacementDecision assess_placement(
    const Dag&, const ProcessorSet&, const NetworkTopology&,
    const std::vector<std::vector<Input>>&, const TcaHeftResult& prefix,
    TaskId task, const ProcessorTrial& winner, const std::vector<TransferRecord>& transfers,
    PlacementRule rule);

}  // namespace hcds::detail
