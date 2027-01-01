// Share the frozen trial, forecast, commit and audit primitives in one translation unit.
#include "../adaptive811/adaptive.cpp"
#include "seven.h"

namespace hcds::look::seven {
double score(double planned,double risk,bool open) {
    detail::validate_time(planned);
    detail::validate_time(risk);
    return open ? planned : detail::add_time(planned,.10*risk);
}

std::size_t choose(const std::array<Audit,Count>& bank,bool open,bool with_serial,bool with_wave) {
    std::size_t winner=Full;
    double best=std::numeric_limits<double>::infinity();
    for (std::size_t k=0;k<Count;++k) {
        if ((k==Serial && !with_serial) || (k==Wave && !with_wave)) continue;
        if (bank[k].stop) throw std::invalid_argument("incomplete reference");
        double value=score(bank[k].planned,bank[k].risk,open);
        if (value<best) {best=value; winner=k;}
    }
    return winner;
}

std::vector<double> deadlines(const Dag& g,const std::vector<TaskId>& topo,
                              const std::vector<double>& fastest,double incumbent) {
    std::vector<double> d(topo.size(),incumbent);
    for (auto it=topo.rbegin();it!=topo.rend();++it) {
        for (const auto& e:g.adjacency()[*it]) {
            // fl(F_parent + min_work) <= d implies the exact sum <= up(d).
            // Outward rounding on subtraction also protects near-cancellation.
            double bound=detail::latest_upper(d[e.to],fastest[e.to]);
            d[*it]=std::min(d[*it],std::max(0.,bound));
        }
    }
    return d;
}

namespace {
bool eligible(const Dag& g,const ProcessorSet& ps,const NetworkTopology& net) {
    // The older reachability certificate omits the path length envelope
    // in the zero-communication shortcut. Keep these inputs on the full path.
    bool distinct=false,traffic=false;
    for (ProcessorId p=1;p<ps.size();++p)
        distinct|=ps.get_processor(p).network_node_id!=ps.get_processor(0).network_node_id;
    for (const auto& row:g.adjacency()) for (const auto& edge:row) traffic|=edge.data_size_bytes>0;
    return distinct && traffic && adaptive::certified(g,ps,net);
}

struct Switches {
    bool slot,prefix,tail,open;
};
Plan run_round(const Dag& g,const ProcessorSet& ps,detail::PlanningRoutes& routes,
               const quality::Inputs& in,const std::vector<TaskId>& sequence,Model model,
               const Switches& flags,const std::vector<double>& d,Audit& a,const Plan* ref) {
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
        a.limit=flags.tail?d[v]:a.incumbent;
        if (a.tasks==n) continue;
        if (flags.prefix && a.planned>detail::up(a.incumbent)) a.stop=1;
        else if (flags.tail && a.finish>detail::up(a.limit)) a.stop=2;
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
                const StaticCommunicationCosts& costs,Mode mode,const std::array<Plan,6>* reference) {
    validate_processor_network_mapping(ps,net);
    Answer a;
    a.enabled=eligible(g,ps,net);
    const bool tail=a.enabled && (mode==Mode::Suffix || mode==Mode::OpenSuffix);
    const Switches flags{
        tail || (a.enabled && (mode==Mode::Slot || mode==Mode::Both)),
        tail || (a.enabled && (mode==Mode::Prefix || mode==Mode::Both)),
        tail,mode==Mode::Open || mode==Mode::OpenSuffix};
    auto single=serial(g,ps);
    a.plan=std::move(single.plan);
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
        if (!flags.open) r.risk=disorder(s,net.link_count());
        r.score=score(r.planned,r.risk,flags.open);
        if (r.score<r.incumbent || (r.score==r.incumbent && k<a.winner)) {
            a.winner=k;
            a.plan=std::move(trial.schedule.plan);
        }
    }
    return a;
}
} // namespace hcds::look::seven
