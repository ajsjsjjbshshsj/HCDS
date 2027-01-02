#include "gates.h"
#include "matrix816.h"
#include "../order810/records.h"
#include "hcds/placement_controls.h"
#include "hcds/fcfs_scheduler.h"
#include "hcds/heft_scheduler.h"
#include "hcds/cpop_scheduler.h"
#include <chrono>
#include <iostream>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace research816 {
using namespace research810;
using namespace hcds::look::adaptive;
using namespace hcds::look;
using Cost=StaticCommunicationCosts;
const std::array<std::string,Count> labels{{"full","ca_topo","wave","rank_q","topo_q","wave_q","serial"}};
const std::array<std::string,9> grid_names{{
    "j0s0","j1s0","jas0","j0s1","j1s1","jas1","j0sa","j1sa","adaptive"}};
const std::array<std::string,5> original{{"probe","probe_join","probe_seal","exact","once"}};
const std::array<std::size_t,5> indices{{1,3,5,7,8}};
const std::array<Order,3> orders{{Order::Rank,Order::Topo,Order::Wave}};

void audit(const std::vector<Sample>& data,const fs::path& dir) {
    Csv runs(dir/"runs.csv","case,method,trace,makespan,compute,service,wait,utilization,trials,probes,excluded,predicted,pick");
    Csv cert(dir/"certificates.csv","case,engine,round,path,load,slot,fan,sweeps,checks,watermark,lower,early,saturated");
    Csv passes(dir/"passes.csv","case,round,pass,end,drops,dirty");
    Csv decisions(dir/"gates.csv","case,engine,round,branches,join,eligible_s,seal,inspected");
    Csv logs(dir/"rounds.csv","case,engine,round,certified,tasks,trials,probes,excluded,stop,planned,risk,score,incumbent,last,finish,limit");
    std::ofstream plans;
    plans.exceptions(std::ios::badbit|std::ios::failbit);
    plans.open(dir/"plans.txt",std::ios::binary);
    plans<<std::setprecision(17);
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
                auto control=k?full_topological_control(g,p,net,costs):
                                FullTcaHeftScheduler{}.schedule(g,p,net,costs);
                test::identical(control,replay(control.plan),s,sim);
            }
            plans<<"case "<<c.name<<"."<<labels[k]<<'\n';
            for (auto v:s.scheduling_order)
                plans<<"task "<<v<<" "<<s.plan.processor_for_task[v]<<" "<<s.finish_times[v]<<'\n';
            for (const auto& tr:s.reservations) {
                std::size_t j=0;
                for (auto& h:tr.hops)
                    plans<<"hop "<<tr.source_task_id<<" "<<tr.destination_task_id<<" "
                         <<tr.dependency_order<<" "<<j++<<" "<<h.link_id<<" "
                         <<h.start_time_s<<" "<<h.finish_time_s<<'\n';
            }
            save(labels[k],s.plan,sim,s.completed_trials,ref[k].probes,0,s.predicted_makespan);
        }
        auto plan=[&](std::size_t k)->const SimulationPlan& {
            return k==Serial?single.plan:ref[k].schedule.plan;
        };
        std::array<repair::History,6> hist;
        for (std::size_t k=0;k<6;++k) {
            auto pred=repair::predict(g,p,net,ref[k].schedule,&hist[k]);
            check(pred.stable && pred.end==replay(plan(k)).makespan_s,"forecast drift");
            for (std::size_t j=0;j<hist[k].size();++j) {
                const auto& step=hist[k][j];
                passes.row(c.name,labels[k],j,step.end,step.drops,step.dirty);
            }
        }
        auto capture=[&](const std::string& name,const seven::Answer& a,const bounds::Proofs& proofs) {
            auto score=[&](std::size_t k) {
                if (k==Serial) return single.time;
                const auto& series=hist[k];
                return name=="once" && series.size()>1?series[1].end:series.back().end;
            };
            std::size_t best=0,trials=0,probes=0,excluded=0;
            for (std::size_t k=0;k<Count;++k) {
                if (score(k)<score(best)) best=k;
                const auto& r=a.rounds[k];
                const auto& b=proofs[k];
                check(r.stop?score(k)>r.incumbent:r.score==score(k),"invalid cutoff or score");
                logs.row(c.name,name,labels[k],a.enabled,r.tasks,r.trials,r.probes,r.excluded,
                         r.stop,r.planned,r.risk,r.score,r.incumbent,r.last,r.finish,r.limit);
                cert.row(c.name,name,labels[k],b.path,b.load,b.slot,b.fan,b.sweeps,b.checks,
                         b.watermark,b.lower,b.early,b.saturated);
                trials+=r.trials;
                probes+=r.probes;
                excluded+=r.excluded;
            }
            check(a.winner==best && a.plan.processor_for_task==plan(best).processor_for_task &&
                  a.plan.execution_order==plan(best).execution_order,"selection drift");
            auto sim=replay(a.plan);
            test::identical_replay(replay(plan(best)),sim);
            save(name,a.plan,sim,trials,probes,excluded,a.rounds[best].planned,labels[best]);
        };
        for (auto mode:{repair::Mode::All,repair::Mode::Stop}) {
            repair::Proofs old{};
            auto ans=repair::schedule(g,p,net,costs,mode,&ref,&old);
            bounds::Proofs proof{};
            for (std::size_t k=0;k<Count;++k) {
                proof[k].path=old[k].path;
                proof[k].load=old[k].load;
                proof[k].sweeps=old[k].sweeps;
            }
            capture(mode==repair::Mode::All?"repair_all":"repair_stop",ans,proof);
        }
        for (std::size_t j=0;j<original.size();++j) {
            bounds::Proofs proof{};
            auto a=bounds::schedule(g,p,net,costs,bounds::options(indices[j]),&ref,&proof);
            capture(original[j],a,proof);
        }
        for (std::size_t j=0;j<grid_names.size();++j) {
            gates::Record log;
            auto a=gates::schedule(g,p,net,costs,gates::grid[j],&ref,&log);
            capture(grid_names[j],a,log.proof);
            for (std::size_t k=0;k<6;++k) {
                const auto& v=log.gate[k];
                decisions.row(c.name,grid_names[j],labels[k],log.branches,v.join,v.eligible_s,v.seal,v.inspected);
            }
        }
    }
    cert.file.close();
    passes.file.close();
    decisions.file.close();
    runs.file.close();
    logs.file.close();
    events.close();
    plans.close();
}

void clocks(std::vector<Sample>& data,const fs::path& dir,int phase) {
    // Only constrain this timing thread. No change to system power or priority.
#ifdef _WIN32
    DWORD_PTR process=0,system=0;
    check(GetProcessAffinityMask(GetCurrentProcess(),&process,&system) && process,"affinity mask");
    const DWORD_PTR core=process & (~process+1);
    check(SetThreadAffinityMask(GetCurrentThread(),core)!=0,"pin timing thread");
    std::cout<<"timing thread mask "<<core<<std::endl;
#endif
    using Clock=std::chrono::steady_clock;
    using Ns=std::chrono::nanoseconds;
    Csv out(dir/("time"+std::to_string(phase)+".csv"),"case,phase,pair,reverse,position,method,ns");
    std::mt19937 rng(816600+phase);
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
            if (name=="repair_stop")
                return time([&]{return repair::schedule(g,ps,net,cost,repair::Mode::Stop);},
                            [](auto& r)->auto&{return r.plan;});
            if (name=="exact" || name=="once") {
                auto opt=bounds::options(name=="once"?8:7);
                return time([&]{return bounds::schedule(g,ps,net,cost,opt);},
                            [](auto& r)->auto&{return r.plan;});
            }
            auto m=std::find(grid_names.begin(),grid_names.end(),name);
            check(m!=grid_names.end(),"clock name");
            auto policy=gates::grid[m-grid_names.begin()];
            return time([&]{return gates::schedule(g,ps,net,cost,policy);},
                        [](auto& r)->auto&{return r.plan;});
        };
        std::vector<std::string> names(grid_names.begin(),grid_names.end());
        names.push_back("exact");
        names.push_back("once");
        names.push_back("repair_stop");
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
} // namespace research816

int main(int argc,char** argv) try {
    using namespace research816;
    if (argc!=3) throw std::invalid_argument("mode output");
    std::string mode=argv[1];
    fs::path dir=argv[2];
    fs::create_directories(dir);
    auto data=research816::matrix();
    if (mode=="catalog") catalog(data,dir);
    else if (mode=="audit") audit(data,dir);
    else if (mode=="1" || mode=="2") clocks(data,dir,mode=="1"?1:2);
    else throw std::invalid_argument("mode");
    return 0;
} catch(const std::exception& e) {std::cerr<<e.what()<<'\n';return 1;}
