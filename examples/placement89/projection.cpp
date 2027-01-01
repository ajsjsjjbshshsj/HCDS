#include "placement.h"
#include "simulation_time.h"
#include <algorithm>
#include <limits>
#include <queue>
#include <stdexcept>
#include <tuple>

namespace hcds::quality {

// Propagate a fixed, predecessor-closed prefix. A slot predecessor is a
// zero-byte edge. No event, assignment or reservation from the evaluator enters.
Projection project(const Dag& g, const ProcessorSet& ps, const NetworkTopology& net,
                   const Inputs& in, const TcaHeftResult& prefix, TaskId x,
                   const ProcessorTrial& trial, const std::vector<TransferRecord>& extra) {
    const auto n = g.tasks().size();
    Projection out{std::vector<double>(n), std::vector<double>(n)};
    std::vector<TaskId> next(n,n);
    std::vector<std::size_t> waiting(n);
    std::vector<bool> placed(n);
    auto machine = [&](TaskId t) {
        return t==x ? trial.processor_id : prefix.plan.processor_for_task[t];
    };
    auto key = [&](TaskId t) {
        return t==x ? std::make_pair(trial.start_time_s,trial.finish_time_s)
                    : std::make_pair(prefix.start_times[t],prefix.finish_times[t]);
    };
    std::size_t left = 0;
    for (ProcessorId p=0; p<ps.size(); ++p) {
        auto order = prefix.plan.execution_order[p];
        if (p==machine(x)) order.push_back(x);
        std::stable_sort(order.begin(),order.end(),[&](TaskId a,TaskId b){return key(a)<key(b);});
        TaskId last = n;
        for (auto v : order) {
            placed[v] = true;
            ++left;
            waiting[v] = in[v].size() + (last!=n);
            if (last!=n) next[last]=v;
            last=v;
        }
    }
    std::vector<std::vector<const TransferRecord*>> paths(n);
    for (auto& t : g.tasks()) paths[t.id].resize(g.adjacency()[t.id].size());
    auto load = [&](const auto& records) {
        for (const auto& r : records) paths[r.source_task_id][r.dependency_order]=&r;
    };
    load(prefix.reservations);
    load(extra);
    // Queue order resolves all predicted completions at t before requests.
    using Event = std::tuple<double,int,TaskId,TaskId,std::size_t,std::size_t>;
    std::priority_queue<Event,std::vector<Event>,std::greater<Event>> events;
    std::vector<double> link_free(net.link_count(),0);
    auto start = [&](TaskId t) {
        out.end[t]=detail::finish_time(out.start[t], ps.execution_time(g.tasks()[t],machine(t)));
        out.q=std::max(out.q,out.end[t]);
        events.emplace(out.end[t],0,t,0,0,0);
    };
    auto signal = [&](TaskId t, double at) {
        if (!waiting[t]) throw std::logic_error("unexpected prefix input");
        out.start[t]=std::max(out.start[t],at);
        if (!--waiting[t]) start(t);
    };
    for (TaskId t=0;t<n;++t) if (placed[t] && !waiting[t]) start(t);
    while (!events.empty()) {
        auto [time,hop,a,b,k,i]=events.top();
        events.pop();
        if (!hop) {
            --left;
            if (next[a]!=n) signal(next[a],time);
            for (std::size_t j=0;j<paths[a].size();++j) {
                auto v=g.adjacency()[a][j].to;
                if (!placed[v]) continue;
                auto path=paths[a][j];
                if (!path || path->route_links.empty()) signal(v,time);
                else events.emplace(time,1,a,v,j,0);
            }
        } else {
            const auto& path=*paths[a][k];
            auto id=path.route_links[i];
            double end=detail::finish_time(std::max(time,link_free[id]),
                                          net.get_link(id).service_time_s(path.data_size_bytes));
            link_free[id]=end;
            if (i+1==path.route_links.size()) signal(b,end);
            else events.emplace(end,1,a,b,k,i+1);
        }
    }
    if (left) throw std::logic_error("cyclic projected slot order");
    return out;
}

// Relax jobs to splittable work, but charge each free segment at most once.
// Sorting by release lets one cursor serve all release suffixes in a single sweep.
double fluid_finish(const IntervalCalendar& slot, std::vector<std::pair<double,double>> jobs) {
    std::sort(jobs.begin(),jobs.end());
    const auto& old=slot.intervals();
    auto it=old.begin();
    double cursor=0;
    for (auto [release,work] : jobs) {
        cursor=std::max(cursor,release);
        while (work>0 && it!=old.end()) {
            if (it->second<=cursor) { ++it; continue; }
            double gap=std::max(0.,it->first-cursor);
            if (gap>=work) break;
            work-=gap;
            cursor=it->second;
            ++it;
        }
        cursor=detail::finish_time(cursor,work);
    }
    return cursor;
}

// Optimistic releases omit future transfers. A pinned job receives both an
// individual contiguous-gap estimate and a shared fluid estimate. Never prune.
Risk slot_risk(const Dag& g, const ProcessorSet& ps, const Inputs& in,
               const TcaHeftResult& prefix, TaskId x, ProcessorId px, const Projection& pred) {
    std::vector<IntervalCalendar> slots(ps.size());
    std::vector<std::vector<std::pair<double,double>>> jobs(ps.size());
    auto end=pred.end;
    Risk risk;
    bool future=false;
    for (auto v : prefix.scheduling_order) {
        if (!future) {
            auto p=v==x ? px : prefix.plan.processor_for_task[v];
            slots[p].insert(pred.start[v],pred.end[v]);
            future=(v==x);
            continue;
        }
        double ready=0;
        for (const auto& e:in[v]) ready=std::max(ready,end[e.source]);
        auto& task=g.tasks()[v];
        ProcessorId pinned=0;
        std::size_t count=0;
        double best=std::numeric_limits<double>::infinity();
        for (ProcessorId p=0;p<ps.size();++p) if (ps.is_memory_feasible(p,task.memory_demand_mb)) {
            ++count;
            pinned=p;
            best=std::min(best,ps.execution_time(task,p));
        }
        if (!count) throw std::domain_error("no eligible processor");
        if (count==1 && best>0) {
            end[v]=slots[pinned].find_earliest(ready,best).second;
            risk.finish=std::max(risk.finish,end[v]);
            jobs[pinned].emplace_back(ready,best);
            ++risk.pinned;
        } else end[v]=detail::finish_time(ready,best);
    }
    for (ProcessorId p=0;p<ps.size();++p)
        risk.finish=std::max(risk.finish,fluid_finish(slots[p],std::move(jobs[p])));
    return risk;
}
} // namespace hcds::quality
