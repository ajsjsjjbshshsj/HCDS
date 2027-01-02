#include "projection813.h"
#include "simulation_time.h"
#include <algorithm>
#include <limits>
#include <stdexcept>
#include <tuple>

namespace hcds::look::critical {
namespace {
constexpr auto none=std::numeric_limits<std::size_t>::max();
struct Op {
    double stamp,duration;
    TaskId source,dest;
    std::size_t edge,index,resource,previous;
    bool task() const {return previous==none;}
    auto key(double ready) const {
        return std::make_tuple(ready,source,dest,edge,index);
    }
};
struct State {
    double start=0,end=0,arrival=0;
    std::size_t before=none;
    bool tight=false;
};
} // namespace

Projection project(const Dag& g,const ProcessorSet& ps,const NetworkTopology& net,
                   const TcaHeftResult& s,View view) {
    const auto n=g.tasks().size();
    if (!n) return {};
    std::vector<Op> ops;
    std::size_t size=n;
    for (const auto& tr:s.reservations) size+=tr.hops.size();
    ops.reserve(size);
    for (const auto& t:g.tasks()) {
        const auto v=t.id,p=s.plan.processor_for_task.at(v);
        auto duration=ps.execution_time(t,p);
        if (!(s.start_times.at(v)<s.finish_times.at(v))) return {s.predicted_makespan};
        ops.push_back({s.start_times[v],duration,v,v,0,0,p,none});
    }
    for (const auto& tr:s.reservations) {
        auto from=tr.source_task_id;
        double request=s.finish_times.at(from);
        for (std::size_t j=0;j<tr.hops.size();++j) {
            const auto& h=tr.hops[j];
            if (!(request<=h.start_time_s && h.start_time_s<h.finish_time_s))
                return {s.predicted_makespan};
            ops.push_back({request,net.get_link(h.link_id).service_time_s(tr.data_size_bytes),
                           tr.source_task_id,tr.destination_task_id,tr.dependency_order,j,h.link_id,from});
            from=ops.size()-1;
            request=h.finish_time_s;
        }
    }
    // Freeze the order once. No simulated requests or observed finishes are fed back.
    std::vector<std::size_t> order;
    order.reserve(size);
    for (std::size_t i=0;i<size;++i) order.push_back(i);
    std::sort(order.begin(),order.end(),[&](auto i,auto j) {
        return ops[i].key(ops[i].stamp)<ops[j].key(ops[j].stamp);
    });
    std::vector<State> state(size);
    std::vector<std::size_t> slot(ps.size(),none),link(net.link_count(),none);
    Projection result;
    for (auto i:order) {
        auto& o=ops[i];
        auto& x=state[i];
        if (o.task()) {
            if (view!=View::NoSlot) {
                x.before=slot[o.resource];
                slot[o.resource]=i;
            }
        } else {
            x.arrival=view==View::Local?o.stamp:state[o.previous].end;
            x.start=x.arrival;
            if (view!=View::NoLink) {
                x.before=link[o.resource];
                link[o.resource]=i;
            }
        }
        if (x.before!=none) x.start=std::max(x.start,state[x.before].end);
        x.end=detail::finish_time(x.start,o.duration);
        if (o.task()) {
            // A direct precedence edge remains valid for a remote dependency:
            // the last hop also contributes its (no earlier) completion.
            for (auto& e:g.adjacency()[i])
                state[e.to].start=std::max(state[e.to].start,x.end);
            result.end=std::max(result.end,x.end);
        } else if (i+1==size || ops[i+1].previous!=i) {
            state[o.dest].start=std::max(state[o.dest].start,x.end);
        }
    }
    // Mark the union of ALL tight paths, including ties at joins and at the exit.
    for (auto iter=order.rbegin();iter!=order.rend();++iter) {
        auto i=*iter;
        const auto& o=ops[i];
        auto& x=state[i];
        if (o.task()) {
            x.tight|=x.end==result.end;
            for (const auto& e:g.adjacency()[i])
                x.tight|=state[e.to].tight && x.end==state[e.to].start;
        } else if (i+1==size || ops[i+1].previous!=i) {
            x.tight|=state[o.dest].tight && x.end==state[o.dest].start;
        }
        if (!x.tight) continue;
        if (x.before!=none && state[x.before].end==x.start) {
            state[x.before].tight=true;
            if (o.task()) ++result.slot_edges;
        }
        if (!o.task() && view!=View::Local && state[o.previous].end==x.start)
            state[o.previous].tight=true;
    }
    for (std::size_t i=n;i<size;++i) {
        auto j=state[i].before;
        if (j!=none && ops[i].key(state[i].arrival)<ops[j].key(state[j].arrival)) {
            ++result.inversions;
            if (state[i].tight || state[j].tight) ++result.critical;
        }
    }
    return result;
}
} // namespace hcds::look::critical
