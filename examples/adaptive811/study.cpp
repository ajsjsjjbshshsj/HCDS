#include "adaptive.h"
#include "matrix.h"
#include "../order810/records.h"
#include "hcds/placement_controls.h"
#include "hcds/fcfs_scheduler.h"
#include "hcds/heft_scheduler.h"
#include "hcds/cpop_scheduler.h"
#include <chrono>
#include <iostream>

namespace research811 {
using namespace research810;
using namespace hcds::look::adaptive;
using namespace hcds::look;
using Cost=StaticCommunicationCosts;
const std::array<std::string,Count> labels{{"full","ca_topo","wave","rank_q","topo_q","wave_q","serial"}};
const std::array<std::string,4> engines{{"plain","cache","cut","fast"}};
const std::array<Order,3> orders{{Order::Rank,Order::Topo,Order::Wave}};

void audit(const std::vector<Sample>& data,const fs::path& dir) {
    Csv runs(dir/"runs.csv","case,method,trace,makespan,compute,service,wait,utilization,trials,probes,excluded,predicted,pick");
    Csv logs(dir/"rounds.csv","case,engine,round,certified,tasks,trials,probes,excluded,stopped,planned,exposure,service,margin,score,incumbent");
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
                      std::size_t trials=0,std::size_t probes=0,std::size_t excluded=0,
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
                     trials,probes,excluded,pred,pick);
        };
        auto fixed=[&](std::string name,SimulationPlan m){save(name,m,replay(m));};
        fixed("fcfs",FcfsScheduler{}.schedule(g,p));
        save("strict",{},StrictFcfsScheduler{}.run(g,p,net));
        fixed("heft",HeftScheduler{}.schedule(g,p,costs).plan);
        fixed("cpop",CpopScheduler{}.schedule(g,p,costs).plan);
        fixed("noqueue",TopologyNoQueueScheduler{}.schedule(g,p,net,costs).plan);
        fixed("peft",quality::peft(g,p,costs));
        auto single=serial(g,p);
        save("serial",single.plan,replay(single.plan),0,0,0,single.time);
        auto joint=JointPlacementScheduler{}.schedule(g,p,net,costs,PlacementRule::Joint);
        fixed("joint",joint.schedule.plan);
        auto both=quality::schedule(g,p,net,costs,{true,true});
        save("both",both.plan.plan,replay(both.plan.plan),both.plan.completed_trials);
        std::array<Plan,6> ref;
        for (std::size_t k=0;k<6;++k) {
            ref[k]=make(g,p,net,costs,orders[k%3],k<3?Model::None:Model::Queue);
            auto& s=ref[k].schedule;
            auto sim=replay(s.plan);
            if (k<2) {
                auto original=k?full_topological_control(g,p,net,costs):
                                FullTcaHeftScheduler{}.schedule(g,p,net,costs);
                test::identical(original,replay(original.plan),s,sim);
            }
            save(labels[k],s.plan,sim,s.completed_trials,ref[k].probes,0,s.predicted_makespan);
        }
        const auto bank=describe(ref,single.time);
        auto record=[&](const std::string& name,const Batch& b) {
            for (std::size_t k=0;k<Count;++k) {
                auto& l=b.logs[k];
                if (k==Wave && name!="bank") continue;
                logs.row(c.name,name,labels[k],b.certified,l.tasks,l.trials,l.probes,l.excluded,
                         l.stopped,l.planned,l.exposure,l.service,l.margin,l.score,l.incumbent);
            }
        };
        record("bank",bank);
        for (bool guarded:{false,true}) {
            auto old=ensemble(g,p,net,costs,Model::Queue,guarded);
            auto& s=old.winner.schedule;
            auto& winner=ref[old.index].schedule;
            auto sim=replay(s.plan);
            test::identical(winner,replay(winner.plan),s,sim);
            save(guarded?"guard6":"open6",s.plan,sim,old.trials,old.probes,0,
                 s.predicted_makespan,labels[old.index]);
        }
        auto ablate=[&](const std::string& name,Gate gate,bool one,bool wave) {
            auto k=select(bank,gate,one,wave);
            auto& m=k==Serial?single.plan:ref[k].schedule.plan;
            std::size_t trials=0,probes=0;
            for (std::size_t j=0;j<6;++j) if (j!=Wave || wave) {
                trials+=bank.logs[j].trials;
                probes+=bank.logs[j].probes;
            }
            save(name,m,replay(m),trials,probes,0,bank.logs[k].planned,labels[k]);
        };
        // Evaluate the same independently planned alternatives with different rules.
        ablate("fixed5",Gate::Fixed,false,false);
        ablate("dynamic5",Gate::Pressure,false,false);
        ablate("dynamic6",Gate::Pressure,false,true);
        ablate("fixed_s",Gate::Fixed,true,false);
        ablate("open_s",Gate::Open,true,false);
        ablate("flat_s",Gate::Constant,true,false);
        auto expected=select(bank,Gate::Pressure,true,false);
        const auto& chosen=expected==Serial?single.plan:ref[expected].schedule.plan;
        auto reference=replay(chosen);
        for (std::size_t j=0;j<engines.size();++j) {
            auto a=solve(g,p,net,costs,static_cast<Engine>(j),&ref);
            check(a.best==expected && a.plan.processor_for_task==chosen.processor_for_task &&
                  a.plan.execution_order==chosen.execution_order,"optimized winner drift");
            auto sim=replay(a.plan);
            test::identical_replay(reference,sim);
            record(engines[j],a);
            std::size_t trials=0,probes=0,excluded=0;
            for (const auto& r:a.logs) {
                trials+=r.trials; probes+=r.probes; excluded+=r.excluded;
            }
            save(engines[j],a.plan,sim,trials,probes,excluded,a.logs[a.best].planned,labels[a.best]);
        }
    }
    runs.file.close(); logs.file.close(); events.close();
}

void clocks(std::vector<Sample>& data,const fs::path& dir,int phase) {
    using Clock=std::chrono::steady_clock;
    using Ns=std::chrono::nanoseconds;
    Csv out(dir/("time"+std::to_string(phase)+".csv"),"case,phase,pair,reverse,position,method,ns");
    std::mt19937 rng(811600+phase);
    std::shuffle(data.begin(),data.end(),rng);
    for (auto& row:data) {
        const auto& c=row.c;
        const auto& g=c.dag;
        const auto& ps=c.ps;
        const auto& net=c.net;
        auto cost=c.costs();
        std::map<std::string,SimulationPlan> refs;
        auto once=[&](const std::string& name) {
            auto time=[&](auto call,auto plan) {
                auto t=Clock::now();
                auto obj=call();
                auto ns=std::chrono::duration_cast<Ns>(Clock::now()-t).count();
                auto& m=plan(obj);
                auto [it,fresh]=refs.try_emplace(name,m);
                check(ns>0 && (fresh || (it->second.execution_order==m.execution_order &&
                      it->second.processor_for_task==m.processor_for_task)),"unstable clock");
                return ns;
            };
            if (name=="full") return time([&]{return FullTcaHeftScheduler{}.schedule(g,ps,net,cost);},
                                            [](auto& r)->auto&{return r.plan;});
            if (name=="guard6") return time([&]{return ensemble(g,ps,net,cost,Model::Queue,true);},
                                            [](auto& r)->auto&{return r.winner.schedule.plan;});
            auto it=std::find(engines.begin(),engines.end(),name);
            check(it!=engines.end(),"clock name");
            auto engine=static_cast<Engine>(it-engines.begin());
            return time([&]{return solve(g,ps,net,cost,engine);},[](auto& r)->auto&{return r.plan;});
        };
        std::vector<std::string> names{"full","guard6","plain","cache","cut","fast"};
        std::shuffle(names.begin(),names.end(),rng);
        for (auto& name:names) once(name);
        for (int pair=0;pair<2;++pair) {
            std::shuffle(names.begin(),names.end(),rng);
            for (int rev=0;rev<2;++rev) {
                if (rev) std::reverse(names.begin(),names.end());
                for (std::size_t i=0;i<names.size();++i)
                    out.row(c.name,phase,pair,rev,i,names[i],once(names[i]));
            }
        }
    }
    out.file.close();
}
} // namespace research811

int main(int argc,char** argv) try {
    using namespace research811;
    if (argc!=4) throw std::invalid_argument("mode output sources");
    std::string mode=argv[1];
    fs::path dir=argv[2];
    fs::create_directories(dir);
    if (mode=="dev" || mode=="demo") {
        auto d=research810::matrix(argv[3]);
        if (mode=="demo") d.erase(std::remove_if(d.begin(),d.end(),[](auto& r) {
            return r.c.name!="sync_810239_direct_p8" && r.c.name!="general_810129_direct_p8";
        }),d.end());
        check(d.size()==(mode=="demo"?2:400),"development split");
        catalog(d,dir);
        audit(d,dir);
        return 0;
    }
    auto data=research811::matrix(argv[3]);
    if (mode=="catalog") catalog(data,dir);
    else if (mode=="audit") audit(data,dir);
    else if (mode=="1" || mode=="2") clocks(data,dir,mode=="1"?1:2);
    else throw std::invalid_argument("mode");
    return 0;
} catch(const std::exception& e) {std::cerr<<e.what()<<'\n';return 1;}
