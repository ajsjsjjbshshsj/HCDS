#pragma once

#include "hcds/joint_placement.h"

namespace hcds {

// 只把原 Full 的任务优先级替换为稳定拓扑序。
TcaHeftResult full_topological_control(const Dag&, const ProcessorSet&, const NetworkTopology&,
                                         const StaticCommunicationCosts&);

// 沿 Full 的前缀记录各条规则会做的选择，始终提交 Full 的获选方案。
JointPlacementResult inspect_full_prefixes(const Dag&, const ProcessorSet&, const NetworkTopology&,
                                          const StaticCommunicationCosts&, PlacementRule);

}  // namespace hcds
