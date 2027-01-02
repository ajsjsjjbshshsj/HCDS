#include "bounds.h"
#include "pruning_time.h"
#include "simulation_time.h"
#include <algorithm>
#include <limits>
#include <stdexcept>
#include <tuple>

namespace hcds::look::bounds {
namespace {
using Id=std::size_t;
constexpr Id none=std::numeric_limits<Id>::max();
struct Hop {
    Id feed,src,dst,edge,index;
    auto key(double t) const {return std::make_tuple(t,src,dst,edge,index);}
};
struct Arc {Id to,next;};

// Permanent dependencies and one replaceable successor per link operation.
// Kahn's queue is ordered by graph readiness, never by simulated event time.
class Graph {
    const Id n;
    std::vector<Hop> hops;
    std::vector<double> work,arrival,end;
    std::vector<std::vector<Id>> lanes;
    std::vector<Arc> arcs;
    std::vector<Id> head,degree,next,pending,ready;

    void edge(Id u,Id v) {
        arcs.push_back({v,head.at(u)});
        head[u]=arcs.size()-1;
        ++degree.at(v);
    }
    bool earlier(Id u,Id v) const {
        return hops[u-n].key(arrival[u])<hops[v-n].key(arrival[v]);
    }
    void reorder(std::vector<Id>& lane) {
        std::sort(lane.begin(),lane.end(),[this](Id i,Id j){return earlier(i,j);});
        for (Id i=0;i<lane.size();++i)
            next[lane[i]]=i+1<lane.size()?lane[i+1]:none;
    }
    double sweep() {
        pending=degree;
        for (Id u=n;u<next.size();++u)
            if (next[u]!=none) ++pending[next[u]];
        std::fill(end.begin(),end.end(),0.);
        ready.clear();
        for (Id u=0;u<n;++u) if (!pending[u]) ready.push_back(u);
        double last=0;
        for (Id j=0;j<ready.size();++j) {
            Id u=ready[j];
            // A message requests service when its feed completes, even if
            // the current order gives it a much later start on the link.
            if (u>=n) arrival[u]=end[hops[u-n].feed];
            end[u]=detail::finish_time(end[u],work[u]);
            if (u<n) last=std::max(last,end[u]);
            auto relax=[&](Id v) {
                end[v]=std::max(end[v],end[u]);
                if (!--pending[v]) ready.push_back(v);
            };
            for (Id i=head[u];i!=none;i=arcs[i].next) relax(arcs[i].to);
            if (next[u]!=none) relax(next[u]);
        }
        if (ready.size()!=work.size()) throw std::logic_error("cyclic resource order");
        return last;
    }
public:
    Graph(const Dag& g,const ProcessorSet& ps,const NetworkTopology& net,
          const TcaHeftResult& s,Id count):n(g.tasks().size()),work(n+count),arrival(n+count),
          end(n+count),lanes(net.link_count()),head(n+count,none),degree(n+count),next(n+count,none) {
        hops.reserve(count);
        ready.reserve(n+count);
        arcs.reserve(2*n+3*count);
        for (const auto& t:g.tasks()) {
            work[t.id]=ps.execution_time(t,s.plan.processor_for_task.at(t.id));
            for (auto& e:g.adjacency()[t.id]) edge(t.id,e.to);
        }
        for (const auto& seq:s.plan.execution_order)
            for (Id i=1;i<seq.size();++i) edge(seq[i-1],seq[i]);
        for (const auto& tr:s.reservations) {
            Id from=tr.source_task_id;
            double stamp=s.finish_times.at(from);
            for (Id j=0;j<tr.hops.size();++j) {
                const auto& h=tr.hops[j];
                Id u=n+hops.size();
                hops.push_back({from,tr.source_task_id,tr.destination_task_id,tr.dependency_order,j});
                edge(from,u);
                work[u]=net.get_link(h.link_id).service_time_s(tr.data_size_bytes);
                lanes.at(h.link_id).push_back(u);
                arrival[u]=stamp;
                from=u;
                stamp=h.finish_time_s;
            }
            if (!tr.hops.empty()) edge(from,tr.destination_task_id);
        }
        for (auto& lane:lanes) reorder(lane);
    }
    // At the smallest arrival on the right of a descent, freeze *strictly*
    // earlier requests. Later ones cannot precede this prefix on any link.
    double relaxed(double tau,std::vector<double>& lower) const {
        lower.assign(work.size(),0.);
        for (const auto& lane:lanes) {
            double free=tau;
            for (auto u:lane) {
                if (arrival[u]<tau) free=std::max(free,end[u]);
                else lower[u]=free;
            }
        }
        double value=0;
        for (Id u:ready) {
            lower[u]=(u>=n && arrival[u]<tau)?end[u]:detail::finish_time(lower[u],work[u]);
            if (u<n) value=std::max(value,lower[u]);
            for (Id i=head[u];i!=none;i=arcs[i].next) {
                auto v=arcs[i].to;
                lower[v]=std::max(lower[v],lower[u]);
            }
        }
        return value;
    }

    Evaluation solve(double upper,Options opt,Evidence& e) {
        std::vector<double> lower;
        std::vector<Id> dirty;
        for (Id i=0;i<=hops.size();++i) {
            double current=sweep();
            ++e.sweeps;
            if (opt.once && i==1) return {current,false};
            dirty.clear();
            double tau=std::numeric_limits<double>::infinity();
            for (Id l=0;l<lanes.size();++l) {
                const auto& lane=lanes[l];
                bool changed=false;
                for (Id j=1;j<lane.size();++j) if (earlier(lane[j],lane[j-1])) {
                    tau=std::min(tau,arrival[lane[j]]);
                    changed=true;
                    if (!opt.seal) break;
                }
                if (changed) dirty.push_back(l);
            }
            if (dirty.empty()) return {current,false};
            // The projected end is only a gate. A current overrun can vanish.
            if (opt.seal && current>detail::up(upper)) {
                ++e.checks;
                e.watermark=tau;
                e.lower=relaxed(tau,lower);
                if (e.lower>detail::up(upper)) return {0,true};
            }
            for (auto l:dirty) reorder(lanes[l]);
        }
        throw std::logic_error("unstable request prefix");
    }
};
} // namespace

Evaluation evaluate(const Dag& g,const ProcessorSet& ps,const NetworkTopology& net,
                    const TcaHeftResult& s,double upper,Options opt,Evidence& e) {
    Id h=0;
    for (const auto& t:g.tasks())
        if (!(s.start_times.at(t.id)<s.finish_times.at(t.id))) return {s.predicted_makespan,false};
    for (const auto& tr:s.reservations) for (const auto& hop:tr.hops) {
        if (!(hop.start_time_s<hop.finish_time_s)) return {s.predicted_makespan,false};
        ++h;
    }
    if (!h) {++e.sweeps; return {s.predicted_makespan,false};}
    return Graph(g,ps,net,s,h).solve(upper,opt,e);
}
} // namespace hcds::look::bounds
