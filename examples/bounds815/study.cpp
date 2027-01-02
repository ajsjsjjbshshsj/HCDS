#include "bounds.h"
#include "matrix815.h"
#include "../order810/records.h"
#include "hcds/placement_controls.h"
#include "hcds/fcfs_scheduler.h"
#include "hcds/heft_scheduler.h"
#include "hcds/cpop_scheduler.h"
#include <chrono>
#include <iostream>

namespace research815 {
using namespace research810;
using namespace hcds::look::adaptive;
using namespace hcds::look;
using Cost=StaticCommunicationCosts;
const std::array<std::string,Count> labels{{"full","ca_topo","wave","rank_q","topo_q","wave_q","serial"}};
const std::array<std::string,9> engines{{"all7","slot7","prefix7","both7","suffix7","zero7","zero_stop","chain_all","chain_stop"}};
const std::array<std::string,4> repairs{{"repair_all","repair_slot","repair_stop","floor_stop"}};
const std::array<std::string,bounds::variants> variants{{
    "off","probe","join","probe_join","seal","probe_seal","join_seal","exact","once"}};
const std::array<Order,3> orders{{Order::Rank,Order::Topo,Order::Wave}};

void audit(const std::vector<Sample>& data,const fs::path& dir) {
    Csv runs(dir/"runs.csv","case,method,trace,makespan,compute,service,wait,utilization,trials,probes,excluded,predicted,pick");
    Csv cert(dir/"certificates.csv","case,engine,round,path,load,slot,fan,sweeps,checks,watermark,lower,early,saturated");
    Csv passes(dir/"passes.csv","case,round,pass,end,drops,dirty");
    Csv bounds(dir/"bounds.csv","case,engine,round,path,load,sweeps");
    Csv features(dir/"features.csv","case,round,view,projected,inversions,critical,slot_edges");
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
                auto original=k?full_topological_control(g,p,net,costs):
                                FullTcaHeftScheduler{}.schedule(g,p,net,costs);
                test::identical(original,replay(original.plan),s,sim);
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
        const auto bank=describe(ref,single.time);
        for (bool guarded:{false,true}) {
            auto old=ensemble(g,p,net,costs,Model::Queue,guarded);
            auto& s=old.winner.schedule;
            auto& winner=ref[old.index].schedule;
            auto sim=replay(s.plan);
            test::identical(winner,replay(winner.plan),s,sim);
            save(guarded?"guard6":"open6",s.plan,sim,old.trials,old.probes,0,
                 s.predicted_makespan,labels[old.index]);
        }
        auto old=solve(g,p,net,costs,Engine::Fast,&ref);
        auto totals=[&](const auto& stats) {
            std::array<std::size_t,3> values{};
            for (const auto& r:stats) {
                values[0]+=r.trials; values[1]+=r.probes; values[2]+=r.excluded;
            }
            return values;
        };
        auto used=totals(old.logs);
        save("fast",old.plan,replay(old.plan),used[0],used[1],used[2],
             old.logs[old.best].planned,labels[old.best]);
        std::array<seven::Audit,Count> library{};
        for (std::size_t k=0;k<Count;++k) {
            library[k].planned=bank.logs[k].planned;
            if (k!=Serial) library[k].risk=seven::disorder(ref[k].schedule,net.link_count());
        }
        auto plan=[&](std::size_t k)->const SimulationPlan& {
            return k==Serial?single.plan:ref[k].schedule.plan;
        };
        auto ablate=[&](const std::string& name,std::size_t k,bool wave) {
            std::size_t trials=0,probes=0;
            for (std::size_t j=0;j<6;++j) if (j!=Wave || wave) {
                trials+=bank.logs[j].trials;
                probes+=bank.logs[j].probes;
            }
            save(name,plan(k),replay(plan(k)),trials,probes,0,library[k].planned,labels[k]);
        };
        ablate("no_wave",seven::choose(library,false,true,false),false);
        ablate("no_single",seven::choose(library,false,false,true),true);
        ablate("zero_s",seven::choose(library,true,true,false),false);
        ablate("pressure7",select(bank,Gate::Pressure,true,true),true);
        using critical::Guard;
        using critical::View;
        critical::Bank original{};
        for (const auto& [name,view]:std::array<std::pair<std::string,View>,4>{{
             {"complete",View::Complete},{"no_slot",View::NoSlot},
             {"no_link",View::NoLink},{"local",View::Local}}}) {
            critical::Bank b{};
            for (std::size_t k=0;k<6;++k) {
                b[k]=critical::project(g,p,net,ref[k].schedule,view);
                const auto& q=b[k];
                features.row(c.name,labels[k],name,q.end,q.inversions,q.critical,q.slot_edges);
                if (view==View::Complete && q.inversions==0)
                    check(q.end==replay(plan(k)).makespan_s,"stable order mismatch");
            }
            if (view==View::Complete) {
                original=b;
                ablate("no_guard",critical::choose(library,b,Guard::Off),true);
                ablate("guard_any",critical::choose(library,b,Guard::Any),true);
                ablate("guard_all",critical::choose(library,b,Guard::Always),true);
            } else {
                ablate(name,critical::choose(library,b,Guard::Critical),true);
                ablate(name+"_bare",critical::choose(library,b,Guard::Off),true);
            }
        }
        std::array<repair::History,6> hist;
        for (std::size_t k=0;k<6;++k) {
            auto pred=repair::predict(g,p,net,ref[k].schedule,&hist[k]);
            check(pred.stable && hist[k].front().end==original[k].end &&
                  hist[k].front().drops==original[k].inversions,"inconsistent first pass");
            for (std::size_t j=0;j<hist[k].size();++j) {
                const auto& step=hist[k][j];
                passes.row(c.name,labels[k],j,step.end,step.drops,step.dirty);
            }
            check(pred.end==replay(plan(k)).makespan_s,"repaired estimate mismatch");
        }
        auto value=[&](std::size_t k,std::size_t cap,bool floor) {
            if (k==Serial) return single.time;
            auto x=hist[k][std::min(cap,hist[k].size()-1)].end;
            return floor?std::max(x,library[k].planned):x;
        };
        auto pick=[&](std::size_t cap,bool floor) {
            std::size_t best=0;
            for (std::size_t k=1;k<Count;++k)
                if (value(k,cap,floor)<value(best,cap,floor)) best=k;
            return best;
        };
        ablate("first_raw",pick(0,false),true);
        ablate("once_raw",pick(1,false),true);
        ablate("twice_raw",pick(2,false),true);
        ablate("once_floor",pick(1,true),true);
        ablate("twice_floor",pick(2,true),true);
        const auto unlimited=std::numeric_limits<std::size_t>::max();
        for (std::size_t j=0;j<repairs.size();++j) {
            repair::Proofs proof{};
            auto a=repair::schedule(g,p,net,costs,static_cast<repair::Mode>(j),&ref,&proof);
            auto k=pick(unlimited,j==3);
            check(a.winner==k && a.plan.processor_for_task==plan(k).processor_for_task &&
                  a.plan.execution_order==plan(k).execution_order,"different corrected plan");
            auto sim=replay(a.plan);
            test::identical_replay(replay(plan(k)),sim);
            for (std::size_t t=0;t<Count;++t) {
                const auto& r=a.rounds[t];
                check(r.stop || r.score==value(t,unlimited,j==3),"corrected score");
                logs.row(c.name,repairs[j],labels[t],a.enabled,r.tasks,r.trials,r.probes,r.excluded,
                         r.stop,r.planned,r.risk,r.score,r.incumbent,r.last,r.finish,r.limit);
                bounds.row(c.name,repairs[j],labels[t],proof[t].path,proof[t].load,proof[t].sweeps);
            }
            used=totals(a.rounds);
            save(repairs[j],a.plan,sim,used[0],used[1],used[2],a.rounds[k].planned,labels[k]);
        }
        for (std::size_t j=0;j<engines.size();++j) {
            auto a=j>=7?critical::schedule(g,p,net,costs,j==8,&ref):
                        seven::schedule(g,p,net,costs,static_cast<seven::Mode>(j),&ref);
            const bool open=j>=5 && j<7;
            const auto expected=j>=7?critical::choose(library,original,Guard::Critical):seven::choose(library,open);
            check(a.winner==expected && a.plan.processor_for_task==plan(expected).processor_for_task &&
                  a.plan.execution_order==plan(expected).execution_order,"winner drift");
            auto sim=replay(a.plan);
            test::identical_replay(replay(plan(expected)),sim);
            for (std::size_t k=0;k<Count;++k) {
                const auto& r=a.rounds[k];
                double risk=j>=7?std::max(0.,original[k].end-library[k].planned):(open?0:library[k].risk);
                check(r.stop || r.risk==risk,"risk drift");
                logs.row(c.name,engines[j],labels[k],a.enabled,r.tasks,r.trials,r.probes,r.excluded,
                         r.stop,r.planned,r.risk,r.score,r.incumbent,r.last,r.finish,r.limit);
            }
            used=totals(a.rounds);
            save(engines[j],a.plan,sim,used[0],used[1],used[2],a.rounds[expected].planned,labels[expected]);
        }
        for (std::size_t j=0;j<variants.size();++j) {
            bounds::Proofs proofs{};
            auto opt=bounds::options(j);
            auto a=bounds::schedule(g,p,net,costs,opt,&ref,&proofs);
            const auto cap=opt.once?std::size_t(1):unlimited;
            const auto best=pick(cap,false);
            check(a.winner==best && a.plan.processor_for_task==plan(best).processor_for_task &&
                  a.plan.execution_order==plan(best).execution_order,"new winner drift");
            auto sim=replay(a.plan);
            test::identical_replay(replay(plan(best)),sim);
            for (std::size_t k=0;k<Count;++k) {
                const auto& r=a.rounds[k];
                const auto& b=proofs[k];
                check(r.stop?value(k,cap,false)>r.incumbent:r.score==value(k,cap,false),"score drift");
                logs.row(c.name,variants[j],labels[k],a.enabled,r.tasks,r.trials,r.probes,r.excluded,
                         r.stop,r.planned,r.risk,r.score,r.incumbent,r.last,r.finish,r.limit);
                cert.row(c.name,variants[j],labels[k],b.path,b.load,b.slot,b.fan,b.sweeps,b.checks,
                         b.watermark,b.lower,b.early,b.saturated);
            }
            used=totals(a.rounds);
            save(variants[j],a.plan,sim,used[0],used[1],used[2],a.rounds[best].planned,labels[best]);
        }
    }
    cert.file.close();
    passes.file.close(); bounds.file.close(); features.file.close(); runs.file.close(); logs.file.close(); events.close(); plans.close();
}

void clocks(std::vector<Sample>& data,const fs::path& dir,int phase) {
    using Clock=std::chrono::steady_clock;
    using Ns=std::chrono::nanoseconds;
    Csv out(dir/("time"+std::to_string(phase)+".csv"),"case,phase,pair,reverse,position,method,ns");
    std::mt19937 rng(815600+phase);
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
            auto m=std::find(variants.begin(),variants.end(),name);
            check(m!=variants.end(),"clock name");
            auto opt=bounds::options(m-variants.begin());
            return time([&]{return bounds::schedule(g,ps,net,cost,opt);},[](auto& r)->auto&{return r.plan;});
        };
        std::vector<std::string> names(variants.begin(),variants.end());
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
} // namespace research815

int main(int argc,char** argv) try {
    using namespace research815;
    if (argc!=3) throw std::invalid_argument("mode output");
    std::string mode=argv[1];
    fs::path dir=argv[2];
    fs::create_directories(dir);
    auto data=research815::matrix();
    if (mode=="catalog") catalog(data,dir);
    else if (mode=="audit") audit(data,dir);
    else if (mode=="1" || mode=="2") clocks(data,dir,mode=="1"?1:2);
    else throw std::invalid_argument("mode");
    return 0;
} catch(const std::exception& e) {std::cerr<<e.what()<<'\n';return 1;}
