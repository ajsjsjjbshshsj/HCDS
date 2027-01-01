#include "order.h"
#include "inputs.h"
#include "records.h"
#include "hcds/placement_controls.h"
#include "hcds/fcfs_scheduler.h"
#include "hcds/heft_scheduler.h"
#include "hcds/cpop_scheduler.h"
#include <chrono>
#include <iostream>

namespace research810 {
using namespace hcds::look;
using Cost=StaticCommunicationCosts;
struct Mode { std::string name; Order order; Model model; };
const std::vector<Mode> grid{
    {"full",Order::Rank,Model::None},{"ca_topo",Order::Topo,Model::None},{"wave",Order::Wave,Model::None},
    {"rank_net",Order::Rank,Model::Transit},{"topo_net",Order::Topo,Model::Transit},{"wave_net",Order::Wave,Model::Transit},
    {"rank_q",Order::Rank,Model::Queue},{"topo_q",Order::Topo,Model::Queue},{"wave_q",Order::Wave,Model::Queue}
};

SimulationPlan serial(const Case& c) {
    // A useful simple control when almost all edges are expensive.
    double best=std::numeric_limits<double>::infinity();
    ProcessorId win=0;
    for (ProcessorId p=0;p<c.ps.size();++p) {
        double end=0;
        for (const auto& t:c.dag.tasks()) {
            if (!c.ps.is_memory_feasible(p,t.memory_demand_mb)) {
                end=std::numeric_limits<double>::infinity();
                break;
            }
            end+=c.ps.execution_time(t,p);
        }
        if (end<best) {best=end; win=p;}
    }
    check(std::isfinite(best),"no common machine for serial control");
    SimulationPlan s;
    s.processor_for_task.assign(c.dag.tasks().size(),win);
    s.execution_order.resize(c.ps.size());
    s.execution_order[win]=c.dag.topological_order();
    return s;
}

void audit(const std::vector<Sample>& data,const fs::path& dir) {
    Csv runs(dir/"runs.csv","case,method,trace,makespan,compute,service,wait,utilization,trials,probes,delayed,predicted,pick");
    Csv choices(dir/"choices.csv","case,method,step,task,eft,chosen,eft_s,chosen_s,base_score,score");
    std::ofstream events;
    events.exceptions(std::ios::failbit|std::ios::badbit);
    events.open(dir/"trace.txt",std::ios::binary);
    events<<std::setprecision(17);
    for (const auto& sample:data) {
        auto& c=sample.c;
        auto& g=c.dag;
        auto& p=c.ps;
        auto& net=c.net;
        const auto costs=c.costs();
        auto replay=[&](const SimulationPlan& m){return Simulator{}.run(g,p,net,m);};
        std::vector<std::pair<SimulationPlan,std::string>> saved;
        auto save=[&](std::string name,const SimulationPlan& m,const SimulationResult& sim,
                      std::size_t trials=0,std::size_t probes=0,std::size_t delayed=0,
                      std::optional<double> pred=std::nullopt,std::string pick="na") {
            std::string id=c.name+"."+name;
            auto old=std::find_if(saved.begin(),saved.end(),[&](const auto& item) {
                return item.first.processor_for_task==m.processor_for_task && item.first.execution_order==m.execution_order;
            });
            if (old==saved.end()) {
                trace(events,id,sim,m);
                saved.emplace_back(m,id);
            } else id=old->second;
            runs.row(c.name,name,id,sim.makespan_s,sim.total_computation_time_s,
                     sim.total_communication_service_time_s,sim.total_link_wait_time_s,
                     sim.total_communication_service_time_s/(net.link_count()*sim.makespan_s),
                     trials,probes,delayed,pred,pick);
        };
        auto fixed=[&](std::string name,SimulationPlan m){save(name,m,replay(m));};
        fixed("fcfs",FcfsScheduler{}.schedule(g,p));
        save("strict",{},StrictFcfsScheduler{}.run(g,p,net));
        fixed("heft",HeftScheduler{}.schedule(g,p,costs).plan);
        fixed("cpop",CpopScheduler{}.schedule(g,p,costs).plan);
        fixed("noqueue",TopologyNoQueueScheduler{}.schedule(g,p,net,costs).plan);
        fixed("peft",quality::peft(g,p,costs));
        fixed("serial",serial(c));
        auto both=quality::schedule(g,p,net,costs,{true,true});
        save("both",both.plan.plan,replay(both.plan.plan),both.plan.completed_trials);
        auto full=FullTcaHeftScheduler{}.schedule(g,p,net,costs);
        auto topo=full_topological_control(g,p,net,costs);
        std::vector<Plan> ref;
        for (const auto& mode:grid) {
            auto r=make(g,p,net,costs,mode.order,mode.model);
            auto& s=r.schedule;
            auto sim=replay(s.plan);
            check(s.completed_trials==full.completed_trials,"trial count");
            if (mode.model==Model::None && mode.order!=Order::Wave) {
                const auto& old=mode.order==Order::Rank ? full:topo;
                test::identical(old,replay(old.plan),s,sim);
            }
            std::size_t k=0;
            for (auto& t:r.choices)
                choices.row(c.name,mode.name,k++,t.task,t.eft,t.chosen,t.base_finish,t.finish,t.base_score,t.score);
            save(mode.name,s.plan,sim,s.completed_trials,r.probes,r.delayed,s.predicted_makespan);
            ref.push_back(std::move(r));
        }
        for (std::string name:{"net6","open6","guard6"}) {
            auto model=name=="net6"?Model::Transit:Model::Queue;
            auto e=ensemble(g,p,net,costs,model,name!="open6");
            auto k=e.index+((model==Model::Queue && e.index>=3)?3:0);
            auto& s=e.winner.schedule;
            auto sim=replay(s.plan);
            auto& old=ref.at(k).schedule;
            test::identical(old,replay(old.plan),s,sim);
            save(name,s.plan,sim,e.trials,e.probes,e.delayed,s.predicted_makespan,grid[k].name);
        }
    }
    runs.file.close(); choices.file.close(); events.close();
}

void time_pairs(std::vector<Sample>& data,const fs::path& dir,int phase) {
    using Clock=std::chrono::steady_clock;
    using Ns=std::chrono::nanoseconds;
    using Pair=std::pair<std::string,std::string>;
    std::vector<Pair> contrasts{{"full","guard6"},{"both","guard6"},{"wave","wave_q"},{"net6","guard6"}};
    Csv out(dir/("time"+std::to_string(phase)+".csv"),"case,phase,a,b,round,order,a_ns,b_ns");
    std::mt19937 rng(810600+phase);
    std::shuffle(data.begin(),data.end(),rng);
    for (const auto& sample:data) {
        auto& c=sample.c;
        const auto cost=c.costs();
        std::map<std::string,SimulationPlan> refs;
        auto once=[&](const std::string& name) {
            auto measure=[&](auto call,auto select) {
                auto start=Clock::now();
                auto r=call();
                auto ns=std::chrono::duration_cast<Ns>(Clock::now()-start).count();
                const auto& m=select(r);
                auto [it,fresh]=refs.try_emplace(name,m);
                check(ns>0 && (fresh || (m.processor_for_task==it->second.processor_for_task &&
                      m.execution_order==it->second.execution_order)),"unstable timed output");
                return ns;
            };
            auto& g=c.dag;
            auto& p=c.ps;
            auto& net=c.net;
            if (name=="full") return measure([&]{return FullTcaHeftScheduler{}.schedule(g,p,net,cost);},
                                              [](auto& r)->auto&{return r.plan;});
            if (name=="both") return measure([&]{return quality::schedule(g,p,net,cost,{true,true});},
                                              [](auto& r)->auto&{return r.plan.plan;});
            if (name=="wave" || name=="wave_q")
                return measure([&]{return make(g,p,net,cost,Order::Wave,name=="wave"?Model::None:Model::Queue);},
                               [](auto& r)->auto&{return r.schedule.plan;});
            if (name=="guard6" || name=="net6")
                return measure([&]{return ensemble(g,p,net,cost,name=="net6"?Model::Transit:Model::Queue,true);},
                               [](auto& r)->auto&{return r.winner.schedule.plan;});
            throw std::logic_error("unknown method");
        };
        std::shuffle(contrasts.begin(),contrasts.end(),rng);
        for (const auto& [a,b]:contrasts) {
            once(a); once(b);
            std::array<int,4> order{0,1,0,1};
            std::shuffle(order.begin(),order.end(),rng);
            int k=0;
            for (int ba:order) {
                auto t1=once(ba?b:a);
                auto t2=once(ba?a:b);
                out.row(c.name,phase,a,b,k++,ba?"BA":"AB",ba?t2:t1,ba?t1:t2);
            }
        }
    }
    out.file.close();
}
} // namespace research810

int main(int argc,char** argv) try {
    using namespace research810;
    if (argc!=4) throw std::invalid_argument("mode output source_directory");
    std::string mode=argv[1];
    fs::path dir=argv[2];
    fs::create_directories(dir);
    if (mode=="demo" || mode=="dev") {
        auto d=study89::matrix(argv[3]);
        d.erase(std::remove_if(d.begin(),d.end(),[&](const Sample& r){
            return r.family=="slot" || (mode=="demo" && r.c.name!="general_890129_rack_p4");
        }),d.end());
        check(d.size()==(mode=="demo"?1:348),"incomplete development set");
        catalog(d,dir);
        audit(d,dir);
        return 0;
    }
    auto d=matrix(argv[3]);
    if (mode=="catalog") catalog(d,dir);
    else if (mode=="audit") audit(d,dir);
    else if (mode=="1" || mode=="2") time_pairs(d,dir,mode=="1"?1:2);
    else throw std::invalid_argument("unknown command");
    return 0;
} catch(const std::exception& error) {std::cerr<<error.what()<<'\n'; return 1;}
