// One translation unit shares the original Full trial, commit and Step 8.9 implementation.
#include "../placement89/planner.cpp"
#include "order.h"
#include <limits>
#include <cmath>

namespace hcds::look {
std::vector<TaskId> wave(const Dag& dag,const ProcessorSet& ps) {
    auto result=dag.topological_order();
    std::vector<std::size_t> depth(result.size());
    std::vector<double> work(result.size());
    for (auto x:result) {
        work[x]=average_computation_cost(dag.tasks()[x],ps);
        for (const auto& e:dag.adjacency()[x])
            depth[e.to]=std::max(depth[e.to],depth[x]+1);
    }
    // Siblings from a short producer may start returning data while long ones run.
    std::sort(result.begin(),result.end(),[&](TaskId a,TaskId b) {
        return std::tie(depth[a],work[a],a)<std::tie(depth[b],work[b],b);
    });
    return result;
}

namespace {
struct Gather {
    double ready=0;
    std::map<LinkId,double> free;
};

// One independent hypothesis per (unplaced child, feasible receiver).
// No mutation during scoring and no insertion into the planner's calendars.
class Forecast {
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
    Forecast(const Dag& d,const ProcessorSet& p,const NetworkTopology& n,Model m,Plan& r):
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

    double score(TaskId x,const ProcessorTrial& t,bool apply=false) {
        double value=t.finish_time_s;
        if (model==Model::None) return value;
        for (const auto& edge:dag.adjacency()[x]) {
            double best=std::numeric_limits<double>::infinity();
            for (auto& [q,h]:state[edge.to]) {
                if (!apply) ++stats.probes;
                double end=arrival(t,edge,q,h,apply);
                if (apply) h.ready=end;
                if (std::isfinite(end))
                    best=std::min(best,detail::add_time(end,ps.execution_time(dag.tasks()[edge.to],q)));
            }
            value=std::max(value,best);
        }
        if (apply) state[x].clear();
        return value;
    }
};
} // namespace

Plan make(const Dag& dag,const ProcessorSet& ps,const NetworkTopology& net,
          const StaticCommunicationCosts& costs,Order order,Model model) {
    validate_processor_network_mapping(ps,net);
    Plan r;
    auto& s=r.schedule;
    s.upward_ranks=compute_upward_ranks(dag,ps,costs);
    if (order==Order::Rank) s.scheduling_order=order_by_upward_ranks(dag,s.upward_ranks);
    else if (order==Order::Topo) s.scheduling_order=dag.topological_order();
    else s.scheduling_order=wave(dag,ps);
    const auto in=collect_inputs(dag);
    const auto n=in.size();
    s.plan.processor_for_task.resize(n);
    s.plan.execution_order.resize(ps.size());
    s.trials.resize(n);
    s.data_ready_times.resize(n);
    s.start_times.resize(n);
    s.finish_times.resize(n);
    Calendars slots(ps.size()),links(net.link_count());
    detail::PlanningRoutes routes(net,false,nullptr);
    Forecast forecast(dag,ps,net,model,r);
    for (auto x:s.scheduling_order) {
        const auto& task=dag.tasks()[x];
        std::vector<Candidate> trials;
        std::vector<double> scores;
        for (ProcessorId p=0;p<ps.size();++p) {
            if (!ps.is_memory_feasible(p,task.memory_demand_mb)) continue;
            auto t=try_placement(task,p,in[x],ps,routes,s,slots[p],&links,nullptr,nullptr);
            if (!t) continue;
            ++s.completed_trials;
            s.trials[x].push_back(t->timing);
            scores.push_back(forecast.score(x,t->timing));
            trials.push_back(std::move(*t));
        }
        if (trials.empty()) throw std::domain_error("no reachable placement");
        if (!std::all_of(scores.begin(),scores.end(),[](double v){return std::isfinite(v);}))
            for (std::size_t k=0;k<trials.size();++k) scores[k]=trials[k].timing.finish_time_s;
        std::size_t eft=0,chosen=0;
        auto finish=[&](std::size_t k){return trials[k].timing.finish_time_s;};
        for (std::size_t k=1;k<trials.size();++k) {
            if (finish(k)<finish(eft)) eft=k;
            if (std::make_pair(scores[k],finish(k))<std::make_pair(scores[chosen],finish(chosen)))
                chosen=k;
        }
        auto& win=trials[chosen];
        r.choices.push_back({x,trials[eft].timing.processor_id,win.timing.processor_id,
                             finish(eft),finish(chosen),scores[eft],scores[chosen]});
        forecast.score(x,win.timing,true);
        commit(x,std::move(win),slots,links,s);
    }
    for (auto& seq:s.plan.execution_order)
        std::stable_sort(seq.begin(),seq.end(),[&](TaskId a,TaskId b) {
            return std::tie(s.start_times[a],s.finish_times[a])<std::tie(s.start_times[b],s.finish_times[b]);
        });
    return r;
}
} // namespace hcds::look

namespace hcds::look {
std::size_t select_plan(const std::vector<double>& forecasts,bool guard) {
    if (forecasts.empty()) throw std::invalid_argument("empty planning set");
    for (double t:forecasts) detail::validate_time(t);
    auto k=std::min_element(forecasts.begin(),forecasts.end())-forecasts.begin();
    // The threshold is a planning margin. It gives no replay guarantee.
    return guard && !(1.20*forecasts[k]<forecasts.front()) ? 0 : std::size_t(k);
}

Ensemble ensemble(const Dag& dag,const ProcessorSet& ps,const NetworkTopology& net,
                  const StaticCommunicationCosts& costs,Model forecast,bool guard) {
    if (forecast==Model::None) throw std::invalid_argument("missing forecast");
    std::vector<Plan> plans;
    std::vector<double> predictions;
    Ensemble out;
    for (auto model:{Model::None,forecast})
        for (auto order:{Order::Rank,Order::Topo,Order::Wave}) {
            auto s=make(dag,ps,net,costs,order,model);
            predictions.push_back(s.schedule.predicted_makespan);
            out.trials+=s.schedule.completed_trials;
            out.probes+=s.probes;
            out.delayed+=s.delayed;
            plans.push_back(std::move(s));
        }
    out.index=select_plan(predictions,guard);
    out.winner=std::move(plans[out.index]);
    return out;
}
} // namespace hcds::look
