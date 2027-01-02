// Reuse the frozen 8.14 scheduler and all earlier controls for paired tests.
#include "../repair814/scheduler.cpp"
#include "bounds.h"

namespace hcds::look::bounds {
using namespace seven;
using repair::volume;

namespace {
// Same queue forecast as 8.10. Only non-committing queries may be truncated.
class ProbeForecast {
    const Dag& dag;
    const ProcessorSet& ps;
    const NetworkTopology& net;
    Model model;
    Plan& stats;
    std::vector<std::map<ProcessorId,Gather>> state;
    std::map<std::tuple<ProcessorId,ProcessorId,double>,std::optional<Route>> cache;

    double arrival(const ProcessorTrial& t,const Edge& edge,ProcessorId q,Gather& g,bool apply) {
        auto p=t.processor_id;
        double clock=t.finish_time_s;
        if (p!=q && edge.data_size_bytes>0) {
            auto [it,miss]=cache.try_emplace(std::make_tuple(p,q,edge.data_size_bytes));
            if (miss) it->second=net.find_route(ps.get_processor(p).network_node_id,
                                  ps.get_processor(q).network_node_id,edge.data_size_bytes);
            if (!it->second) return std::numeric_limits<double>::infinity();
            for (auto id:it->second->links) {
                auto pos=g.free.find(id);
                if (pos!=g.free.end() && clock<pos->second) {
                    clock=pos->second;
                    if (!apply) ++stats.delayed;
                }
                clock=detail::finish_time(clock,net.get_link(id).service_time_s(edge.data_size_bytes));
                if (apply && model!=Model::Transit) g.free[id]=clock;
            }
        }
        return std::max(clock,g.ready);
    }
public:
    ProbeForecast(const Dag& d,const ProcessorSet& p,const NetworkTopology& n,Model m,Plan& r):
      dag(d),ps(p),net(n),model(m),stats(r) {
        if (model==Model::None) return;
        state.resize(dag.tasks().size());
        for (const auto& t:dag.tasks()) {
            auto& options=state[t.id];
            for (ProcessorId q=0;q<ps.size();++q) {
                if (!ps.is_memory_feasible(q,t.memory_demand_mb)) continue;
                options.try_emplace(q);
            }
        }
    }

    double score(TaskId x,const ProcessorTrial& t,bool apply,bool limited,double incumbent,Evidence& audit) {
        double value=t.finish_time_s;
        if (model==Model::None) return value;
        for (const auto& edge:dag.adjacency()[x]) {
            // Remaining children can only increase the prefix maximum.
            if (!apply && limited && value>detail::up(incumbent)) {
                ++audit.early;
                return value;
            }
            double best=std::numeric_limits<double>::infinity();
            for (auto& [q,h]:state[edge.to]) {
                if (!apply) ++stats.probes;
                double end=arrival(t,edge,q,h,apply);
                if (apply) h.ready=end;
                if (std::isfinite(end))
                    best=std::min(best,detail::add_time(end,ps.execution_time(dag.tasks()[edge.to],q)));
                // Later receivers can only decrease this minimum. They
                // cannot change the outer maximum once it dominates.
                if (!apply && limited && best<value) {
                    ++audit.saturated;
                    break;
                }
            }
            value=std::max(value,best);
        }
        if (apply) state[x].clear();
        return value;
    }
};

struct Fan {
    TaskId task=std::numeric_limits<TaskId>::max();
    double earliest=0,work=0;
    void add(TaskId v,double arrival,double duration,double budget) {
        if (task!=v) {
            task=v;
            earliest=arrival;
            work=0;
        }
        earliest=std::min(earliest,arrival);
        work=volume(work,duration,budget);
    }
};
Plan plan_round(const Dag& g,const ProcessorSet& ps,detail::PlanningRoutes& routes,
               const quality::Inputs& in,const std::vector<TaskId>& sequence,Model model,
               const Switches& flags,const std::vector<double>& d,Audit& a,const Plan* ref,Evidence& proof,Options opt) {
    Plan out;
    auto& s=out.schedule;
    const auto n=sequence.size();
    s.plan.processor_for_task.resize(n);
    s.plan.execution_order.resize(ps.size());
    s.start_times.resize(n);
    s.finish_times.resize(n);
    s.data_ready_times.resize(n);
    Calendars slots(ps.size()),links(routes.topology.link_count());
    ProbeForecast forecast(g,ps,routes.topology,model,out);
    if (ref && ref->schedule.scheduling_order!=sequence) throw std::logic_error("changed task order");
    std::vector<double> path(n),cpu(ps.size()),volume_by_link(links.size());
    std::vector<std::vector<TaskId>> order(opt.join?ps.size():0);
    std::vector<Fan> fan(opt.join?links.size():0);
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
            double threshold=chosen?best:std::numeric_limits<double>::infinity();
            double key=forecast.score(v,trial->timing,false,opt.probe,threshold,proof);
            if (ref && opt.probe && model==Model::Queue) {
                const auto before_audit=out.probes;
                double exact=forecast.score(v,trial->timing,false,false,threshold,proof);
                out.probes=before_audit;
                if (key!=exact && !(key>detail::up(threshold) && exact>=key))
                    throw std::logic_error("unsafe forecast cutoff");
            }
            detail::validate_time(key);
            if (!chosen || std::tie(key,trial->timing.finish_time_s)<
                           std::tie(best,chosen->timing.finish_time_s)) {
                best=key;
                chosen=std::move(*trial);
            }
        }
        if (!chosen) throw std::domain_error("no placement");
        forecast.score(v,chosen->timing,true,false,0,proof);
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
        proof.fan=proof.slot=0;
        for (const auto& edge:in[v]) earliest=std::max(earliest,path[edge.source]);
        for (std::size_t j=before;j<s.reservations.size();++j) {
            const auto& tr=s.reservations[j];
            double arrival=path[tr.source_task_id];
            for (const auto& h:tr.hops) {
                auto span=routes.topology.get_link(h.link_id).service_time_s(tr.data_size_bytes);
                auto& sum=volume_by_link[h.link_id];
                sum=volume(sum,span,a.incumbent);
                proof.load=std::max(proof.load,sum);
                if (opt.join && &h==&tr.hops.back()) {
                    auto& group=fan[h.link_id];
                    group.add(v,arrival,span,a.incumbent);
                    // This subset already has to reach the same consumer.
                    // A later input may lower the group's minimum release.
                    auto bound=std::nextafter(group.earliest+group.work,0.);
                    proof.fan=std::max(proof.fan,bound);
                }
                arrival=detail::finish_time(arrival,span);
            }
            earliest=std::max(earliest,arrival);
        }
        auto p=s.plan.processor_for_task[v];
        double work=ps.execution_time(task,p);
        cpu[p]=volume(cpu[p],work,a.incumbent);
        proof.load=std::max(proof.load,cpu[p]);
        if (opt.join) {
            auto& placed=order[p];
            auto pos=std::lower_bound(placed.begin(),placed.end(),s.start_times[v],
                [&](TaskId w,double t){return s.start_times[w]<t;});
            if (pos!=placed.begin()) proof.slot=path[*(pos-1)];
            placed.insert(pos,v);
            earliest=std::max({earliest,proof.slot,proof.fan});
        }
        path[v]=proof.path=detail::finish_time(earliest,work);
        if (a.tasks==n && !opt.join) continue;
        if (proof.load>detail::up(a.incumbent)) a.stop=3;
        else if (proof.path>detail::up(d[v])) a.stop=4;
        if (a.stop) break;
    }
    a.probes=out.probes;
    if (!a.stop && opt.join) s.plan.execution_order=std::move(order);
    else if (!a.stop) for (auto& seq:s.plan.execution_order)
        std::stable_sort(seq.begin(),seq.end(),[&](TaskId v,TaskId w) {
            return std::tie(s.start_times[v],s.finish_times[v])<std::tie(s.start_times[w],s.finish_times[w]);
        });
    return out;
}
} // namespace

Answer schedule(const Dag& g,const ProcessorSet& ps,const NetworkTopology& net,
                const StaticCommunicationCosts& costs,Options opt,const std::array<Plan,6>* reference,Proofs* proof) {
    validate_processor_network_mapping(ps,net);
    Answer a;
    a.enabled=eligible(g,ps,net);
    Proofs scratch{};
    if (proof) *proof={};
    auto& audit=proof?*proof:scratch;
    const bool tail=a.enabled;
    const Switches flags{tail,tail,tail,false};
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
            trial=plan_round(g,ps,routes,in,seq,model,flags,d,r,ref,audit[k],opt);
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
            auto local=opt;
            if (!a.enabled || local.once) local.seal=false;
            const auto q=evaluate(g,ps,net,s,r.incumbent,local,audit[k]);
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
                auto i=opt.once?std::min<std::size_t>(1,history.size()-1):history.size()-1;
                if (history.at(i).end<=r.incumbent || ref->schedule.predicted_makespan<r.planned)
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
} // namespace hcds::look::bounds
