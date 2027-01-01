// Reuse the frozen private Full trial, link isolation and commit functions.
// This isolated target excludes the separate tca_heft_scheduler.cpp object.
#include "tca_heft_scheduler.cpp"
#include "placement.h"

namespace hcds::quality {
namespace {
struct Pair {
    std::size_t local;
    TaskId join;
};
using Trials = std::vector<Candidate>;

std::optional<std::size_t> find(const Trials& options, ProcessorId p) {
    for (std::size_t k=0;k<options.size();++k)
        if (options[k].timing.processor_id==p) return k;
    return std::nullopt;
}

// The lowest local EFT among senders sharing an already used link.
// Prefer an existing join as the diagnostic receiver, then the smaller ID.
std::optional<Pair> expanded(const TcaHeftResult& plan, const Inputs& in, const Trials& options,
                             const Candidate& keep, const std::map<LinkId,TaskId>& receiver) {
    using Key = std::tuple<double,ProcessorId,bool,TaskId,std::size_t>;
    std::optional<Key> best;
    for (const auto& tr : keep.transfers) {
        auto p=plan.plan.processor_for_task[tr.source_task_id];
        auto k=find(options,p);
        if (!k || p==keep.timing.processor_id) continue;
        for (const auto& hop : tr.hops) {
            auto old=receiver.find(hop.link_id);
            if (old==receiver.end() || hop.start_time_s==hop.finish_time_s) continue;
            auto j=old->second;
            Key key{options[*k].timing.finish_time_s,p,in[j].size()<2,j,*k};
            if (!best || key<*best) best=key;
        }
    }
    if (!best) return std::nullopt;
    return Pair{std::get<4>(*best),std::get<3>(*best)};
}

Projection original(const TcaHeftResult& prefix, const PlacementOption& opt, TaskId j,
                    TaskId x, const PlacementComparison& c, bool local) {
    Projection out{prefix.start_times,prefix.finish_times,
                   std::max({c.other_finish_s,opt.corrected.join_s,opt.corrected.x_s})};
    out.end[x]=opt.corrected.x_s;
    out.end[j]=opt.corrected.join_s;
    // Recover exact starts by the same slot walk as the legacy projection.
    for (auto v : {j,x}) {
        auto p=v==x ? opt.trial.processor_id : prefix.plan.processor_for_task[j];
        double ready=v==x ? (local ? c.request_x_s : c.corrected_x.finish_time_s)
                          : (local ? prefix.data_ready_times[j]
                                   : std::max(prefix.data_ready_times[j],c.corrected_join.finish_time_s));
        double prev=0;
        for (auto t:prefix.plan.execution_order[p]) {
            if (t!=v && prefix.finish_times[t]<= (v==x ? opt.trial.start_time_s : prefix.start_times[j]))
                prev=std::max(prev,out.end[t]);
        }
        out.start[v]=std::max(prev,ready);
        if (out.start[v]>out.end[v]) throw std::overflow_error("invalid slot estimate");
    }
    return out;
}
} // namespace

Result schedule(const Dag& dag, const ProcessorSet& ps, const NetworkTopology& net,
                const StaticCommunicationCosts& costs, Policy policy, bool observe_full,
                std::optional<TaskId> force) {
    validate_processor_network_mapping(ps,net);
    if (policy.score!=PlacementRule::Joint && policy.score!=PlacementRule::XOnly &&
        policy.score!=PlacementRule::JoinOnly) throw std::invalid_argument("unknown comparison");
    if (policy.risk && policy.score!=PlacementRule::Joint)
        throw std::invalid_argument("risk belongs to the joint objective");
    Result result;
    auto& plan=result.plan;
    plan.upward_ranks=compute_upward_ranks(dag,ps,costs);
    plan.scheduling_order=order_by_upward_ranks(dag,plan.upward_ranks);
    auto in=collect_inputs(dag);
    auto n=in.size();
    plan.plan.processor_for_task.resize(n);
    plan.plan.execution_order.resize(ps.size());
    plan.trials.resize(n);
    plan.data_ready_times.resize(n);
    plan.start_times.resize(n);
    plan.finish_times.resize(n);
    Calendars slots(ps.size()),links(net.link_count());
    detail::PlanningRoutes routes(net,false,nullptr);
    std::map<LinkId,TaskId> receiver;
    bool forced=false;
    for (auto x:plan.scheduling_order) {
        Trials trials;
        std::size_t w=0;
        auto& task=dag.tasks()[x];
        for (ProcessorId p=0;p<ps.size();++p) {
            if (!ps.is_memory_feasible(p,task.memory_demand_mb)) continue;
            auto option=try_placement(task,p,in[x],ps,routes,plan,slots[p],&links,nullptr,nullptr);
            if (!option) continue;
            ++plan.completed_trials;
            plan.trials[x].push_back(option->timing);
            if (trials.empty() || option->timing.finish_time_s<trials[w].timing.finish_time_s)
                w=trials.size();
            trials.push_back(std::move(*option));
        }
        if (trials.empty()) throw std::domain_error("no reachable position");
        const auto& keep=trials[w];
        auto old=detail::assess_placement(dag,ps,net,in,plan,x,keep.timing,keep.transfers,
                                          PlacementRule::Joint);
        result.projections+=old.projections;
        std::optional<Pair> pair;
        if (old.comparison) {
            auto& c=*old.comparison;
            pair=Pair{find(trials,c.local.trial.processor_id).value(),c.join};
        } else if (policy.wide && !old.projections) {
            pair=expanded(plan,in,trials,keep,receiver);
            if (pair) result.projections+=2;
        }
        if (!pair && old.projections) ++result.rejected;
        if (pair) try {
            auto j=pair->join;
            const auto& move=trials[pair->local];
            auto estimate=[&](const Candidate& v,bool local) {
                if (!old.comparison) return project(dag,ps,net,in,plan,x,v.timing,v.transfers);
                const auto& c=*old.comparison;
                return original(plan,local ? c.local : c.keep,j,x,c,local);
            };
            auto a=estimate(keep,false), b=estimate(move,true);
            Decision d{x,j,keep.timing.processor_id,move.timing.processor_id,!old.comparison,
                       a.end[x],b.end[x],a.end[j],b.end[j],a.q,b.q};
            if (policy.risk) {
                d.r0=slot_risk(dag,ps,in,plan,x,d.keep,a);
                d.r1=slot_risk(dag,ps,in,plan,x,d.move,b);
            }
            auto score=[&](const Projection& p,const Risk& r) {
                if (policy.score==PlacementRule::XOnly) return p.end[x];
                if (policy.score==PlacementRule::JoinOnly) return p.end[j];
                return std::max(p.q,r.finish);
            };
            d.s0=score(a,d.r0);
            d.s1=score(b,d.r1);
            result.decisions.push_back(d);
            if (force && *force==x) { w=pair->local; forced=true; }
            else if (!observe_full && !force && d.moved()) w=pair->local;
        } catch (const std::overflow_error&) {
            ++result.rejected; // Only estimates may fail softly. Full trial errors propagate.
        }
        if (policy.wide) for (auto& tr:trials[w].transfers) for (auto& hop:tr.hops) {
            if (hop.finish_time_s==hop.start_time_s) continue;
            auto [it,first]=receiver.emplace(hop.link_id,x);
            auto key=[&](TaskId v){return std::make_pair(in[v].size()<2,v);};
            if (!first && key(x)<key(it->second)) it->second=x;
        }
        commit(x,std::move(trials[w]),slots,links,plan);
    }
    if (force && !forced) throw std::invalid_argument("unavailable forced move");
    for (auto& order:plan.plan.execution_order) {
        std::stable_sort(order.begin(),order.end(),[&](TaskId a,TaskId b) {
            return std::tie(plan.start_times[a],plan.finish_times[a]) <
                   std::tie(plan.start_times[b],plan.finish_times[b]);
        });
    }
    return result;
}
} // namespace hcds::quality
