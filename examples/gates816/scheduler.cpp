// Share the original static functions in one translation unit. The baselines
// themselves are compiled unchanged and timed via their original entry points.
#include "../bounds815/scheduler.cpp"
#include "gates.h"

namespace hcds::look::gates {
using namespace seven;

bool use_join(std::size_t branches,std::size_t n,double incumbent,double serial) {
    // Repeated fan-out can serialize on a slot or the final incoming link.
    // A tight incumbent can also make the path deadline effective on sparse DAGs.
    return (n && branches>=n/4+(n%4!=0)) || incumbent<=0.375*serial;
}

bool use_seal(double incumbent,const TcaHeftResult& plan,std::size_t& inspected) {
    // These signals only buy a check. The current forecast never rejects a plan.
    inspected=0;
    if (!(plan.predicted_makespan>incumbent+incumbent/16)) return false;
    for (const auto& tr:plan.reservations) {
        ++inspected;
        if (tr.hops.size()>1) return true;
    }
    return false;
}

Answer schedule(const Dag& g,const ProcessorSet& ps,const NetworkTopology& net,
                const StaticCommunicationCosts& costs,Policy policy,const std::array<Plan,6>* reference,Record* record) {
    validate_processor_network_mapping(ps,net);
    Answer a;
    a.enabled=eligible(g,ps,net);
    Record scratch{};
    if (record) *record={};
    auto& report=record?*record:scratch;
    auto& audit=report.proof;
    const bool tail=a.enabled;
    const Switches flags{tail,tail,tail,false};
    auto single=serial(g,ps);
    auto& first=a.rounds[Serial];
    first.planned=first.score=single.time;
    first.tasks=g.tasks().size();
    const auto in=collect_inputs(g);
    // A single-input branch is cheap to count using the existing input lists.
    if (tail && policy.j==Rule::Auto) {
        for (const auto& inputs:in)
            if (inputs.size()==1 && g.adjacency()[inputs.front().source].size()>=3)
                ++report.branches;
    }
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
        auto& gate=report.gate[k];
        gate.join=tail && (policy.j==Rule::On || (policy.j==Rule::Auto &&
                  use_join(report.branches,in.size(),r.incumbent,single.time)));
        bounds::Options opt{true,gate.join,false,false};
        Plan trial;
        if (a.enabled) {
            const auto& seq=order==Order::Rank?rank:(order==Order::Topo?topo:breadth);
            trial=bounds::plan_round(g,ps,routes,in,seq,model,flags,d,r,ref,audit[k],opt);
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
        if (!r.stop) {
            const auto& s=trial.schedule;
            if (ref && (ref->schedule.plan.processor_for_task!=s.plan.processor_for_task ||
                        ref->schedule.plan.execution_order!=s.plan.execution_order ||
                        ref->schedule.predicted_makespan!=r.planned ||
                        ref->schedule.reservations.size()!=s.reservations.size()))
                throw std::logic_error("complete round mismatch");
            gate.eligible_s=tail;
            gate.seal=tail && (policy.s==Rule::On || (policy.s==Rule::Auto &&
                      use_seal(r.incumbent,s,gate.inspected)));
            opt.seal=gate.seal;
            const auto q=bounds::evaluate(g,ps,net,s,r.incumbent,opt,audit[k]);
            if (q.stopped) r.stop=5;
            else {
                r.score=q.time;
                r.risk=r.score-r.planned;
            }
        }
        if (r.stop) {
            if (ref) {
                repair::History history;
                repair::predict(g,ps,net,ref->schedule,&history);
                if (history.back().end<=r.incumbent || ref->schedule.predicted_makespan<r.planned)
                    throw std::logic_error("unsafe round stop");
            }
            continue;
        }
        if (r.score<r.incumbent || (r.score==r.incumbent && k<a.winner)) {
            a.winner=k;
            a.plan=std::move(trial.schedule.plan);
        }
    }
    if (a.winner==Serial) a.plan=std::move(single.plan);
    return a;
}
} // namespace hcds::look::gates
