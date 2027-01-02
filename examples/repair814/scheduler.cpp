// Share the frozen slot, forecast and reference validation code with 8.13.
#include "../critical813/scheduler.cpp"
#include "repair.h"

namespace hcds::look::repair {
using namespace seven;

double volume(double accumulated,double duration,double incumbent) {
    // Conditional on completion by incumbent, every operation can round
    // down by at most one ulp there. Round both arithmetic steps outward.
    double allowance=detail::up(incumbent)-incumbent;
    if (duration<=allowance) return accumulated;
    auto span=std::nextafter(duration-allowance,0.);
    return std::max(accumulated,std::nextafter(accumulated+span,0.));
}

namespace {
// Same visit/placement and audit as seven::run_round. Only the evidence
// needed to end a partial round differs for scores that may fall below P.
Plan bounded_round(const Dag& g,const ProcessorSet& ps,detail::PlanningRoutes& routes,
               const quality::Inputs& in,const std::vector<TaskId>& sequence,Model model,
               const Switches& flags,const std::vector<double>& d,Audit& a,const Plan* ref,Witness& proof) {
    Plan out;
    auto& s=out.schedule;
    const auto n=sequence.size();
    s.plan.processor_for_task.resize(n);
    s.plan.execution_order.resize(ps.size());
    s.start_times.resize(n);
    s.finish_times.resize(n);
    s.data_ready_times.resize(n);
    Calendars slots(ps.size()),links(routes.topology.link_count());
    Forecast forecast(g,ps,routes.topology,model,out);
    if (ref && ref->schedule.scheduling_order!=sequence) throw std::logic_error("changed task order");
    std::vector<double> path(n),cpu(ps.size()),volume_by_link(links.size());
    for (auto v:sequence) {
        const auto& task=g.tasks()[v];
        double ready=0,best=0;
        if (flags.slot) for (const auto& edge:in[v])
            ready=std::max(ready,s.finish_times[edge.source]);
        std::optional<Candidate> chosen;
        for (ProcessorId p=0;p<ps.size();++p) {
            if (!ps.is_memory_feasible(p,task.memory_demand_mb)) continue;
            if (chosen && flags.slot) {
                auto lower=slots[p].find_earliest(ready,ps.execution_time(task,p)).second;
                if (lower>detail::up(best)) {
                    ++a.excluded;
                    if (ref) {
                        const auto& trials=ref->schedule.trials[v];
                        auto t=std::find_if(trials.begin(),trials.end(),
                                            [&](const auto& x){return x.processor_id==p;});
                        if (t==trials.end() || lower>t->finish_time_s || t->finish_time_s<=best)
                            throw std::logic_error("invalid slot rejection");
                    }
                    continue;
                }
            }
            auto trial=try_placement(task,p,in[v],ps,routes,s,slots[p],&links,nullptr,nullptr);
            if (!trial) throw std::logic_error("invalid reachability certificate");
            ++a.trials;
            double key=forecast.score(v,trial->timing);
            detail::validate_time(key);
            if (!chosen || std::tie(key,trial->timing.finish_time_s)<
                           std::tie(best,chosen->timing.finish_time_s)) {
                best=key;
                chosen=std::move(*trial);
            }
        }
        if (!chosen) throw std::domain_error("no placement");
        forecast.score(v,chosen->timing,true);
        const auto before=s.reservations.size();
        commit(v,std::move(*chosen),slots,links,s);
        if (ref) adaptive::audit_step(s,ref->schedule,v,before);
        ++a.tasks;
        a.last=v;
        a.planned=s.predicted_makespan;
        a.finish=s.finish_times[v];
        a.limit=d[v];
        // A planned finish is not a lower bound on the corrected score.
        // Ignore resource waits; charge only already committed work.
        double earliest=0;
        for (const auto& edge:in[v]) earliest=std::max(earliest,path[edge.source]);
        for (std::size_t j=before;j<s.reservations.size();++j) {
            const auto& tr=s.reservations[j];
            double arrival=path[tr.source_task_id];
            for (const auto& h:tr.hops) {
                auto span=routes.topology.get_link(h.link_id).service_time_s(tr.data_size_bytes);
                auto& sum=volume_by_link[h.link_id];
                sum=volume(sum,span,a.incumbent);
                proof.load=std::max(proof.load,sum);
                arrival=detail::finish_time(arrival,span);
            }
            earliest=std::max(earliest,arrival);
        }
        auto p=s.plan.processor_for_task[v];
        double work=ps.execution_time(task,p);
        cpu[p]=volume(cpu[p],work,a.incumbent);
        proof.load=std::max(proof.load,cpu[p]);
        path[v]=proof.path=detail::finish_time(earliest,work);
        if (a.tasks==n) continue;
        if (proof.load>detail::up(a.incumbent)) a.stop=3;
        else if (proof.path>detail::up(d[v])) a.stop=4;
        if (a.stop) break;
    }
    a.probes=out.probes;
    if (!a.stop) for (auto& seq:s.plan.execution_order)
        std::stable_sort(seq.begin(),seq.end(),[&](TaskId v,TaskId w) {
            return std::tie(s.start_times[v],s.finish_times[v])<std::tie(s.start_times[w],s.finish_times[w]);
        });
    return out;
}
} // namespace

Answer schedule(const Dag& g,const ProcessorSet& ps,const NetworkTopology& net,
                const StaticCommunicationCosts& costs,repair::Mode mode,const std::array<Plan,6>* reference,Proofs* proof) {
    validate_processor_network_mapping(ps,net);
    Answer a;
    a.enabled=eligible(g,ps,net);
    Proofs scratch{};
    if (proof) *proof={};
    auto& audit=proof?*proof:scratch;
    const bool cut=a.enabled && mode!=repair::Mode::All;
    const bool bounded=cut && mode==repair::Mode::Stop;
    const bool floor=mode==repair::Mode::Floor;
    const bool tail=bounded || (cut && floor);
    const Switches flags{cut,tail,tail,false};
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
            if (bounded) trial=bounded_round(g,ps,routes,in,seq,model,flags,d,r,ref,audit[k]);
            else trial=run_round(g,ps,routes,in,seq,model,flags,d,r,ref);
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
            if (ref) {
                const auto& other=ref->schedule;
                auto q=predict(g,ps,net,other);
                if ((floor?std::max(q.end,other.predicted_makespan):q.end)<=r.incumbent ||
                    other.predicted_makespan<r.planned)
                    throw std::logic_error("unsafe corrected-round stop");
            }
            continue;
        }
        const auto& s=trial.schedule;
        if (ref && (ref->schedule.plan.processor_for_task!=s.plan.processor_for_task ||
                    ref->schedule.plan.execution_order!=s.plan.execution_order ||
                    ref->schedule.predicted_makespan!=r.planned ||
                    ref->schedule.reservations.size()!=s.reservations.size()))
            throw std::logic_error("complete round mismatch");
        const auto q=predict(g,ps,net,s);
        audit[k].sweeps=q.sweeps;
        r.score=floor?std::max(r.planned,q.end):q.end;
        r.risk=r.score-r.planned;
        if (r.score<r.incumbent || (r.score==r.incumbent && k<a.winner)) {
            a.winner=k;
            a.plan=std::move(trial.schedule.plan);
        }
    }
    if (a.winner==Serial) a.plan=std::move(single.plan);
    return a;
}
} // namespace hcds::look::repair
