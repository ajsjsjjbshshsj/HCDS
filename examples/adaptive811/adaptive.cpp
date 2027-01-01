// The previous study embeds Full's private try/commit functions. Include it once
// so the optimized engine uses the exact same input calendars and forecast.
#include "../order810/order.cpp"
#include "adaptive.h"

namespace hcds::look::adaptive {

SerialPlan serial(const Dag& dag,const ProcessorSet& ps) {
    const auto order=dag.topological_order();
    double best=std::numeric_limits<double>::infinity();
    ProcessorId winner=0;
    for (ProcessorId p=0;p<ps.size();++p) {
        double t=0;
        for (auto v:order) {
            const auto& task=dag.tasks()[v];
            if (!ps.is_memory_feasible(p,task.memory_demand_mb)) {
                t=std::numeric_limits<double>::infinity();
                break;
            }
            t=detail::finish_time(t,ps.execution_time(task,p));
        }
        if (t<best) { best=t; winner=p; }
    }
    if (!std::isfinite(best)) throw std::domain_error("no common processor");
    SerialPlan out;
    out.time=best;
    out.plan.processor_for_task.assign(order.size(),winner);
    out.plan.execution_order.resize(ps.size());
    out.plan.execution_order[winner]=order;
    return out;
}

double premium(double forecast,double exposure,double service,Gate gate) {
    for (double t:{forecast,exposure,service}) detail::validate_time(t);
    if (exposure>service) throw std::invalid_argument("invalid pressure");
    if (gate==Gate::Open) return 0;
    if (gate==Gate::Fixed) return .20;
    if (gate==Gate::Constant) return .05;
    return exposure>0 ? .20*(exposure/detail::add_time(forecast,service)):0;
}

// A path of additions in the forecast can follow an input plan, then a
// hypothetical join queue. Include both and the final receiver computation.
bool certified(const Dag& dag,const ProcessorSet& ps,const NetworkTopology& net) {
    detail::RouteSafety safe(dag,ps,net);
    double smallest=std::numeric_limits<double>::infinity(),largest=0;
    std::size_t count=1;
    for (auto& task:dag.tasks()) {
        auto n=dag.adjacency()[task.id].size();
        constexpr auto limit=std::numeric_limits<std::size_t>::max()/2;
        if (n>=limit-count) return false;
        count+=n+1;
        bool any=false;
        for (ProcessorId p=0;p<ps.size();++p) if (ps.is_memory_feasible(p,task.memory_demand_mb)) {
            auto w=ps.execution_time(task,p);
            smallest=std::min(smallest,w);
            largest=std::max(largest,w);
            any=true;
        }
        if (!any) return false;
    }
    return safe.certified(largest,smallest,2*count);
}

namespace {
void pressure(const TcaHeftResult& s,RoundStats& r) {
    for (const auto& tr:s.reservations) for (const auto& h:tr.hops) {
        const auto span=h.finish_time_s-h.start_time_s;
        r.exposure=detail::add_time(r.exposure,std::min(h.waiting_time_s,span));
        r.service=detail::add_time(r.service,span);
    }
    r.margin=premium(r.planned,r.exposure,r.service,Gate::Pressure);
    r.score=r.planned*(1+r.margin);
    detail::validate_time(r.score);
}

void audit_step(const TcaHeftResult& plan,const TcaHeftResult& ref,TaskId x,std::size_t first) {
    if (ref.plan.processor_for_task[x]!=plan.plan.processor_for_task[x] ||
        ref.start_times[x]!=plan.start_times[x] || ref.finish_times[x]!=plan.finish_times[x] ||
        ref.data_ready_times[x]!=plan.data_ready_times[x])
        throw std::logic_error("prefix decision drift");
    for (auto i=first;i<plan.reservations.size();++i) {
        const auto& a=plan.reservations[i];
        const auto& b=ref.reservations.at(i);
        if (a.source_task_id!=b.source_task_id || a.destination_task_id!=b.destination_task_id ||
            a.dependency_order!=b.dependency_order || a.route_links!=b.route_links ||
            a.route_nodes!=b.route_nodes || a.hops.size()!=b.hops.size())
            throw std::logic_error("prefix path drift");
        for (std::size_t j=0;j<a.hops.size();++j) {
            const auto& u=a.hops[j]; const auto& v=b.hops[j];
            if (u.link_id!=v.link_id || u.start_time_s!=v.start_time_s ||
                u.finish_time_s!=v.finish_time_s || u.waiting_time_s!=v.waiting_time_s)
                throw std::logic_error("prefix hop drift");
        }
    }
}

// Full or queue objective. Old Forecast returns the maximum of current EFT
// and child terms. A slot lower bound can only reject above the best SCORE.
Plan pass(const Dag& g,const ProcessorSet& ps,detail::PlanningRoutes& routes,
          const quality::Inputs& inputs,const std::vector<TaskId>& order,Model model,
          RoundStats& log,bool prune,const Plan* ref) {
    Plan result;
    auto& s=result.schedule;
    const auto n=order.size();
    s.plan.processor_for_task.resize(n);
    s.plan.execution_order.resize(ps.size());
    s.data_ready_times.resize(n);
    s.start_times.resize(n);
    s.finish_times.resize(n);
    Calendars slots(ps.size()),links(routes.topology.link_count());
    Forecast forecast(g,ps,routes.topology,model,result);
    if (ref && ref->schedule.scheduling_order!=order) throw std::logic_error("order drift");
    for (auto x:order) {
        const auto& task=g.tasks()[x];
        std::optional<Candidate> win;
        double best=0,release=0;
        if (prune) for (auto& input:inputs[x])
            release=std::max(release,s.finish_times[input.source]);
        for (ProcessorId p=0;p<ps.size();++p) {
            if (!ps.is_memory_feasible(p,task.memory_demand_mb)) continue;
            if (prune && win) {
                auto lower=slots[p].find_earliest(release,ps.execution_time(task,p)).second;
                if (lower>detail::up(best)) {
                    ++log.excluded;
                    if (ref) {
                        auto& trials=ref->schedule.trials[x];
                        auto it=std::find_if(trials.begin(),trials.end(),
                                             [&](auto& t){return t.processor_id==p;});
                        if (it==trials.end() || lower>it->finish_time_s || it->finish_time_s<=best)
                            throw std::logic_error("bad candidate bound");
                    }
                    continue;
                }
            }
            auto option=try_placement(task,p,inputs[x],ps,routes,s,slots[p],&links,nullptr,nullptr);
            if (!option) throw std::logic_error("uncertified route");
            ++log.trials;
            double score=forecast.score(x,option->timing);
            detail::validate_time(score);
            if (!win || std::tie(score,option->timing.finish_time_s)<std::tie(best,win->timing.finish_time_s)) {
                best=score;
                win=std::move(*option);
            }
        }
        if (!win) throw std::domain_error("no eligible processor");
        forecast.score(x,win->timing,true);
        auto first=s.reservations.size();
        commit(x,std::move(*win),slots,links,s);
        if (ref) audit_step(s,ref->schedule,x,first);
        ++log.tasks;
        log.planned=s.predicted_makespan;
        if (prune && log.tasks<n && log.planned>detail::up(log.incumbent)) {
            log.stopped=true;
            break;
        }
    }
    log.probes=result.probes;
    if (!log.stopped) for (auto& seq:s.plan.execution_order)
        std::stable_sort(seq.begin(),seq.end(),[&](TaskId a,TaskId b) {
            return std::tie(s.start_times[a],s.finish_times[a])<std::tie(s.start_times[b],s.finish_times[b]);
        });
    return result;
}
} // namespace

Batch describe(const std::array<Plan,6>& bank,double serial_time) {
    Batch b;
    for (std::size_t k=0;k<bank.size();++k) {
        auto& r=b.logs[k];
        const auto& s=bank[k].schedule;
        r.planned=s.predicted_makespan;
        r.tasks=s.scheduling_order.size();
        r.trials=s.completed_trials;
        r.probes=bank[k].probes;
        if (k==Full) r.score=r.planned;
        else pressure(s,r);
    }
    auto& one=b.logs[Serial];
    one.planned=one.score=serial_time;
    one.tasks=b.logs[Full].tasks;
    return b;
}

std::size_t select(const Batch& batch,Gate gate,bool include_serial,bool include_wave) {
    std::size_t k=Full;
    double best=batch.logs[k].planned;
    for (auto i:{Topo,Wave,RankQ,TopoQ,WaveQ,Serial}) {
        if ((i==Serial && !include_serial) || (i==Wave && !include_wave)) continue;
        auto& r=batch.logs[i];
        if (r.stopped || !r.tasks) throw std::logic_error("need complete branch for ablation");
        double score=i==Serial?r.planned:r.planned*(1+premium(r.planned,r.exposure,r.service,gate));
        if (score<best) {best=score; k=i;}
    }
    return k;
}

Batch solve(const Dag& g,const ProcessorSet& ps,const NetworkTopology& net,const StaticCommunicationCosts& cost,
            Engine engine,const std::array<Plan,6>* reference) {
    validate_processor_network_mapping(ps,net);
    Batch b;
    b.certified=certified(g,ps,net);
    const bool cut=b.certified && (engine==Engine::Cut || engine==Engine::Fast);
    const bool cache=engine==Engine::Cache || engine==Engine::Fast;
    const auto in=collect_inputs(g);
    const auto rank=order_by_upward_ranks(g,compute_upward_ranks(g,ps,cost));
    const auto topo=g.topological_order();
    const auto short_first=wave(g,ps);
    detail::PlanningRoutes routes(net,cache);
    auto local=serial(g,ps);
    auto& one=b.logs[Serial];
    one.planned=one.score=local.time;
    one.tasks=topo.size();
    b.best=Serial;
    b.plan=std::move(local.plan);
    for (auto i:{Full,RankQ,WaveQ,TopoQ,Topo}) {
        auto& log=b.logs[i];
        auto order=(i==Full || i==RankQ)?Order::Rank:(i==WaveQ?Order::Wave:Order::Topo);
        auto model=i==Full || i==Topo?Model::None:Model::Queue;
        auto ref=reference?&(*reference)[i]:nullptr;
        log.incumbent=b.logs[b.best].score;
        Plan out;
        if (b.certified) {
            auto& seq=order==Order::Rank?rank:(order==Order::Wave?short_first:topo);
            out=pass(g,ps,routes,in,seq,model,log,cut,ref);
        } else {
            // Unreachable hypotheses and exceptional arithmetic retain the
            // entire old implementation, including its per-task EFT fallback.
            out=make(g,ps,net,cost,order,model);
            log.planned=out.schedule.predicted_makespan;
            log.tasks=topo.size();
            log.trials=out.schedule.completed_trials;
            log.probes=out.probes;
        }
        if (log.stopped) {
            if (ref && ref->schedule.predicted_makespan<log.planned)
                throw std::logic_error("invalid prefix cutoff");
            continue;
        }
        if (ref && (ref->schedule.plan.execution_order!=out.schedule.plan.execution_order ||
                    ref->schedule.plan.processor_for_task!=out.schedule.plan.processor_for_task ||
                    ref->schedule.predicted_makespan!=log.planned))
            throw std::logic_error("plan drift");
        if (i==Full) log.score=log.planned;
        else pressure(out.schedule,log);
        const auto prev=b.logs[b.best].score;
        if (log.score<prev || (log.score==prev && i<b.best)) {
            b.best=i;
            b.plan=std::move(out.schedule.plan);
        }
    }
    return b;
}
} // namespace hcds::look::adaptive
