#pragma once
#include "placement.h"

namespace hcds::look {
enum class Order { Rank, Topo, Wave };
enum class Model { None, Transit, Queue };
struct Choice {
    TaskId task;
    ProcessorId eft, chosen;
    double base_finish, finish, base_score, score;
};
struct Plan {
    TcaHeftResult schedule;
    std::vector<Choice> choices;
    std::size_t probes=0, delayed=0;
};
std::vector<TaskId> wave(const Dag&,const ProcessorSet&);
Plan make(const Dag&,const ProcessorSet&,const NetworkTopology&,const StaticCommunicationCosts&,
          Order,Model);
struct Ensemble {
    Plan winner;
    std::size_t index=0, trials=0, probes=0, delayed=0;
};
std::size_t select_plan(const std::vector<double>& forecasts,bool guard);
Ensemble ensemble(const Dag&,const ProcessorSet&,const NetworkTopology&,const StaticCommunicationCosts&,
                  Model,bool guard);
} // namespace hcds::look
