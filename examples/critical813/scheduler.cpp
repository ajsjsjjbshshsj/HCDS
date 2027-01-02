// Reuse the frozen 8.12 round implementation, including its prefix checks.
#include "../diverse812/seven.cpp"
#include "scheduler.h"

namespace hcds::look::critical {
using namespace seven;
std::size_t protect(std::size_t k,const Projection& q,double best,double single,Guard rule) {
    const bool exposed=rule==Guard::Always || (rule==Guard::Any && q.inversions)
                       || (rule==Guard::Critical && q.critical);
    return exposed && single<best*1.025 ? static_cast<std::size_t>(Serial) : k;
}

std::size_t choose(const std::array<seven::Audit,Count>& library,const Bank& b,Guard rule) {
    auto value=[&](auto k){return std::max(library[k].planned,b[k].end);};
    std::size_t k=Full;
    for (std::size_t i=0;i<Count;++i) {
        if (library[i].stop) throw std::invalid_argument("incomplete reference");
        if (value(i)<value(k)) k=i;
    }
    return protect(k,b[k],value(k),library[Serial].planned,rule);
}

Answer schedule(const Dag& g,const ProcessorSet& ps,const NetworkTopology& net,
                const StaticCommunicationCosts& costs,bool prune,const std::array<Plan,6>* reference) {
    validate_processor_network_mapping(ps,net);
    Answer a;
    a.enabled=eligible(g,ps,net);
    const bool tail=a.enabled && prune;
    const Switches flags{tail,tail,tail,false};
    Bank metrics{};
    auto single=serial(g,ps);
    auto& first=a.rounds[Serial];
    first.planned=first.score=single.time;
    first.tasks=g.tasks().size();
    const auto in=collect_inputs(g);
    const auto topo=g.topological_order();
    const auto rank=order_by_upward_ranks(g,compute_upward_ranks(g,ps,costs));
    const auto breadth=wave(g,ps);
    detail::PlanningRoutes routes(net,a.enabled);
    std::vector<double> fastest;
    if (tail) for (const auto& v:g.tasks()) {
        double t=std::numeric_limits<double>::infinity();
        for (ProcessorId p=0;p<ps.size();++p)
            if (ps.is_memory_feasible(p,v.memory_demand_mb)) t=std::min(t,ps.execution_time(v,p));
        fastest.push_back(t);
    }
    std::vector<double> d;
    double previous=-1;
    for (auto k:{Full,RankQ,WaveQ,TopoQ,Wave,Topo}) {
        auto& r=a.rounds[k];
        r.incumbent=a.rounds[a.winner].score;
        if (tail && r.incumbent!=previous) {
            d=deadlines(g,topo,fastest,r.incumbent);
            previous=r.incumbent;
        }
        const auto order=(k==Full || k==RankQ)?Order::Rank:(k==Topo || k==TopoQ?Order::Topo:Order::Wave);
        const auto model=k<RankQ?Model::None:Model::Queue;
        const Plan* ref=reference?&reference->at(k):nullptr;
        Plan trial;
        if (a.enabled) {
            const auto& seq=order==Order::Rank?rank:(order==Order::Topo?topo:breadth);
            trial=run_round(g,ps,routes,in,seq,model,flags,d,r,ref);
        } else {
            trial=make(g,ps,net,costs,order,model);
            const auto& s=trial.schedule;
            r.planned=s.predicted_makespan;
            r.trials=s.completed_trials;
            r.probes=trial.probes;
            r.tasks=s.scheduling_order.size();
            r.limit=r.incumbent;
            if (r.tasks) {r.last=s.scheduling_order.back(); r.finish=s.finish_times[r.last];}
        }
        if (r.stop) {
            if (ref && (ref->schedule.predicted_makespan<=r.incumbent ||
                        ref->schedule.predicted_makespan<r.planned))
                throw std::logic_error("pruned a competitive round");
            continue;
        }
        const auto& s=trial.schedule;
        if (ref && (ref->schedule.plan.processor_for_task!=s.plan.processor_for_task ||
                    ref->schedule.plan.execution_order!=s.plan.execution_order ||
                    ref->schedule.predicted_makespan!=r.planned ||
                    ref->schedule.reservations.size()!=s.reservations.size()))
            throw std::logic_error("complete round mismatch");
        metrics[k]=project(g,ps,net,s);
        r.score=std::max(r.planned,metrics[k].end);
        r.risk=r.score-r.planned;
        if (r.score<r.incumbent || (r.score==r.incumbent && k<a.winner)) {
            a.winner=k;
            a.plan=std::move(trial.schedule.plan);
        }
    }
    // The margin can change the final choice, never the pruning threshold.
    a.winner=protect(a.winner,metrics[a.winner],a.rounds[a.winner].score,single.time,Guard::Critical);
    if (a.winner==Serial) a.plan=std::move(single.plan);
    return a;
}
} // namespace hcds::look::critical
