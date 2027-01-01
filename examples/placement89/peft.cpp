#include "placement.h"
#include "simulation_time.h"
#include <algorithm>
#include <limits>
#include <tuple>
#include <queue>

namespace hcds::quality {

// PEFT adapted to memory eligibility. The OCT recurrence uses mean remote
// communication, while actual placement uses directional static costs.
Optimistic table(const Dag& g, const ProcessorSet& ps, const StaticCommunicationCosts& costs) {
    if (ps.size()!=costs.processor_count()) throw std::invalid_argument("processor count");
    auto order=g.topological_order();
    double inf=std::numeric_limits<double>::infinity();
    Optimistic out;
    out.oct.assign(order.size(),std::vector<double>(ps.size(),inf));
    out.rank.resize(order.size());
    for (auto it=order.rbegin();it!=order.rend();++it) {
        TaskId i=*it;
        std::size_t count=0;
        for (ProcessorId p=0;p<ps.size();++p) {
            if (!ps.is_memory_feasible(p,g.tasks()[i].memory_demand_mb)) continue;
            double value=0;
            for (const auto& e:g.adjacency()[i]) {
                double best=inf;
                for (ProcessorId q=0;q<ps.size();++q) if (std::isfinite(out.oct[e.to][q])) {
                    double tail=detail::add_time(out.oct[e.to][q],ps.execution_time(g.tasks()[e.to],q));
                    best=std::min(best,detail::add_time(tail,p==q ? 0 : costs.average_cost(e.data_size_bytes)));
                }
                value=std::max(value,best);
            }
            out.oct[i][p]=value;
            out.rank[i]=detail::add_time(out.rank[i],value);
            ++count;
        }
        if (!count) throw std::domain_error("no eligible position for OCT");
        out.rank[i]/=static_cast<double>(count);
    }
    return out;
}

SimulationPlan peft(const Dag& g, const ProcessorSet& ps, const StaticCommunicationCosts& costs) {
    auto oct=table(g,ps,costs);
    auto n=g.tasks().size();
    SimulationPlan plan;
    plan.processor_for_task.resize(n);
    plan.execution_order.resize(ps.size());
    std::vector<IntervalCalendar> slots(ps.size());
    std::vector<std::vector<std::pair<TaskId,double>>> parents(n);
    std::vector<std::size_t> pending(n);
    std::vector<double> start(n),end(n);
    auto later=[&](TaskId i,TaskId j) {
        return oct.rank[i]==oct.rank[j] ? i>j : oct.rank[i]<oct.rank[j];
    };
    std::priority_queue<TaskId,std::vector<TaskId>,decltype(later)> ready(later);
    for (TaskId v=0;v<n;++v) for (const auto& e:g.adjacency()[v]) {
        parents[e.to].emplace_back(v,e.data_size_bytes);
        ++pending[e.to];
    }
    for (TaskId v=0;v<n;++v) if (!pending[v]) ready.push(v);
    while (!ready.empty()) {
        auto v=ready.top();
        ready.pop();
        double best=std::numeric_limits<double>::infinity();
        auto& winner=plan.processor_for_task[v];
        for (ProcessorId p=0;p<ps.size();++p) if (std::isfinite(oct.oct[v][p])) {
            double r=0;
            for (auto [u,b]:parents[v])
                r=std::max(r,detail::add_time(end[u],costs.cost(plan.processor_for_task[u],p,b)));
            auto [s,f]=slots[p].find_earliest(r,ps.execution_time(g.tasks()[v],p));
            double value=detail::add_time(f,oct.oct[v][p]);
            if (value<best) {best=value; winner=p; start[v]=s; end[v]=f;}
        }
        slots[winner].insert(start[v],end[v]);
        plan.execution_order[winner].push_back(v);
        for (auto& e:g.adjacency()[v]) if (!--pending[e.to]) ready.push(e.to);
    }
    for (auto& order:plan.execution_order)
        std::stable_sort(order.begin(),order.end(),[&](TaskId a,TaskId b) {
            return std::tie(start[a],end[a])<std::tie(start[b],end[b]);
        });
    return plan;
}
} // namespace hcds::quality
