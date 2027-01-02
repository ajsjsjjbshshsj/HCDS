#include "repair.h"
#include "simulation_time.h"
#include <algorithm>
#include <limits>
#include <stdexcept>
#include <tuple>

namespace hcds::look::repair {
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
    Prediction solve(History* log) {
        for (Id i=0;i<=hops.size();++i) {
            Pass pass{sweep()};
            // All keys belong to the same finished pass. Only links with
            // descents change. Rebuild every affected adjacency atomically.
            for (auto& lane:lanes) {
                const auto before=pass.drops;
                for (Id j=1;j<lane.size();++j) pass.drops+=earlier(lane[j],lane[j-1]);
                if (pass.drops!=before) {
                    ++pass.dirty;
                    reorder(lane);
                }
            }
            if (log) log->push_back(pass);
            if (!pass.drops) return {pass.end,i+1,hops.size(),true};
        }
        throw std::logic_error("request prefix failed to grow");
    }
};
} // namespace

Prediction predict(const Dag& g,const ProcessorSet& ps,const NetworkTopology& net,
                   const TcaHeftResult& s,History* log) {
    if (log) log->clear();
    for (const auto& t:g.tasks())
        if (!(s.start_times.at(t.id)<s.finish_times.at(t.id))) return {s.predicted_makespan};
    Id h=0;
    for (const auto& tr:s.reservations) for (const auto& hop:tr.hops) {
        if (!(hop.start_time_s<hop.finish_time_s)) return {s.predicted_makespan};
        ++h;
    }
    if (!h) {
        if (log) log->push_back({s.predicted_makespan});
        return {s.predicted_makespan,1,0,true};
    }
    return Graph(g,ps,net,s,h).solve(log);
}
} // namespace hcds::look::repair
