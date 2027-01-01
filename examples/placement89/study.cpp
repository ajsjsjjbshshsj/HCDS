#include "cases.h"
#include "placement.h"
#include "step86_study.h"
#include "compare_schedules.h"
#include "hcds/placement_controls.h"
#include "hcds/fcfs_scheduler.h"
#include "hcds/heft_scheduler.h"
#include "hcds/cpop_scheduler.h"
#include "step51_cases.h"

namespace study89 {
using namespace hcds;
using namespace hcds::quality;
using test::check;
using records::Csv;
namespace fs=std::filesystem;
using Cost=StaticCommunicationCosts;

std::vector<Sample> development(bool demo) {
    std::vector<Sample> data;
    auto add=[&](Case c) {
        auto name=c.name;
        data.push_back({std::move(c),"dev",name,"dev","na",0,0});
    };
    add(step51::boundary(step51::Boundary::Suffix));
    add(step45::competition(true,3,24));
    if (!demo) for (unsigned seed:{6100u,6101u})
        step6::for_seed(seed,[&](auto x){add(std::move(x.c));});
    return data;
}

void catalog(const std::vector<Sample>& data,const fs::path& dir) {
    Csv design(dir/"design.csv","case,family,group,network,tail,seed,target,ccr,tasks,edges,processors");
    std::ofstream raw;
    raw.exceptions(std::ios::failbit|std::ios::badbit);
    raw.open(dir/"dag.txt",std::ios::binary);
    raw<<std::setprecision(17);
    for (auto& row:data) {
        auto& c=row.c;
        step86::serialize(raw,c);
        design.row(c.name,row.family,row.group,row.network,row.tail,row.seed,row.target,
                   step6::measured_ccr(c),c.dag.tasks().size(),step6::edge_count(c),c.ps.size());
    }
    raw.close();
    design.file.close();
}

struct Files {
    Csv runs,decisions,prefix;
    std::ofstream trace;
    explicit Files(const fs::path& dir)
      :runs(dir/"runs.csv","case,method,trace,makespan,compute,service,wait,utilization,trials,projections,rejected,compared,extended,ties,moved,first"),
       decisions(dir/"decisions.csv","case,method,x,j,keep,move,extended,x0,x1,j0,j1,q0,q1,pinned,r0,r1,s0,s1,moved"),
       prefix(dir/"prefix.csv","case,x,j,extended,x_only,j_only,joint,risk,keep_m,move_m") {
        trace.exceptions(std::ios::failbit|std::ios::badbit);
        trace.open(dir/"trace.txt",std::ios::binary);
        trace<<std::setprecision(17);
    }
    void close() {runs.file.close(); decisions.file.close(); prefix.file.close(); trace.close();}
};

void trace(std::ostream& out,const std::string& id,const SimulationResult& r,const SimulationPlan& plan) {
    out<<"case "<<id<<'\n';
    for (const auto& order:plan.execution_order) {
        out<<"slot";
        for (auto t:order) out<<' '<<t;
        out<<'\n';
    }
    for (const auto& t:r.tasks) {
        check(t.state==TaskState::Completed,"missing task");
        out<<"task "<<t.task_id<<' '<<t.processor_id<<' '<<t.ready_time_s<<' '<<t.start_time_s
           <<' '<<t.finish_time_s<<'\n';
    }
    std::size_t ix=0;
    for (const auto& f:r.transfers) {
        out<<"transfer "<<ix++<<' '<<f.source_task_id<<' '<<f.destination_task_id<<' '
           <<f.dependency_order<<' '<<f.data_size_bytes<<' '<<f.hops.size();
        for (auto v:f.route_nodes) out<<' '<<v;
        out<<'\n';
        std::size_t k=0;
        for (const auto& h:f.hops)
            out<<"hop "<<k++<<' '<<h.link_id<<' '<<h.start_time_s<<' '<<h.finish_time_s
               <<' '<<h.waiting_time_s<<' '<<h.request_round.value()<<'\n';
    }
}

const std::vector<std::pair<std::string,Policy>> policies{
    {"x",{false,false,PlacementRule::XOnly}},{"j",{false,false,PlacementRule::JoinOnly}},
    {"joint",{}},{"risk",{false,true}},{"wide_x",{true,false,PlacementRule::XOnly}},
    {"wide_j",{true,false,PlacementRule::JoinOnly}},{"wide",{true,false}},{"both",{true,true}}
};

void audit(const Case& c,Files& out) {
    const auto& g=c.dag;
    const auto& p=c.ps;
    const auto& net=c.net;
    const auto costs=c.costs();
    const auto full=FullTcaHeftScheduler{}.schedule(g,p,net,costs);
    auto replay=[&](const SimulationPlan& plan){return Simulator{}.run(g,p,net,plan);};
    auto base=replay(full.plan);
    std::vector<std::pair<SimulationPlan,std::string>> saved;
    auto save=[&](const std::string& name,const SimulationPlan& plan,const SimulationResult& run,
                  std::size_t trials=0,const Result* r=nullptr) {
        std::string id=c.name+"."+name;
        if (name!="strict") {
            auto loc=std::find_if(saved.begin(),saved.end(),[&](const auto& item) {
                return item.first.processor_for_task==plan.processor_for_task &&
                       item.first.execution_order==plan.execution_order;
            });
            if (loc==saved.end()) {
                trace(out.trace,id,run,plan);
                saved.emplace_back(plan,id);
            } else id=loc->second;
        } else trace(out.trace,id,run,plan);
        std::size_t moved=0,ties=0,extra=0;
        if (r) for (auto& d:r->decisions) {
            moved+=d.moved();
            ties+=d.s0==d.s1;
            extra+=d.extended;
            check(d.r0.pinned==d.r1.pinned,"changed eligible set");
            out.decisions.row(c.name,name,d.x,d.join,d.keep,d.move,d.extended,d.x0,d.x1,d.j0,d.j1,
                              d.q0,d.q1,d.r0.pinned,d.r0.finish,d.r1.finish,d.s0,d.s1,d.moved());
        }
        std::optional<TaskId> first;
        for (auto t:full.scheduling_order)
            if (run.tasks[t].processor_id!=full.plan.processor_for_task[t]) { first=t; break; }
        out.runs.row(c.name,name,id,run.makespan_s,run.total_computation_time_s,
                     run.total_communication_service_time_s,run.total_link_wait_time_s,
                     run.total_communication_service_time_s/(net.link_count()*run.makespan_s),
                     trials,r?r->projections:0,r?r->rejected:0,r?r->decisions.size():0,
                     extra,ties,moved,first);
    };
    auto baseline=[&](const std::string& name,const SimulationPlan& m){save(name,m,replay(m));};
    save("full",full.plan,base,full.completed_trials);
    baseline("fcfs",FcfsScheduler{}.schedule(g,p));
    save("strict",{},StrictFcfsScheduler{}.run(g,p,net));
    baseline("heft",HeftScheduler{}.schedule(g,p,costs).plan);
    baseline("cpop",CpopScheduler{}.schedule(g,p,costs).plan);
    baseline("peft",peft(g,p,costs));
    baseline("noqueue",TopologyNoQueueScheduler{}.schedule(g,p,net,costs).plan);
    baseline("ca_topo",full_topological_control(g,p,net,costs).plan);
    for (auto& [name,policy]:policies) {
        auto a=schedule(g,p,net,costs,policy);
        auto sim=replay(a.plan.plan);
        if (!policy.wide && !policy.risk) {
            auto old=JointPlacementScheduler{}.schedule(g,p,net,costs,policy.score);
            test::identical(old.schedule,replay(old.schedule.plan),a.plan,sim);
        }
        if (a.plan.plan.processor_for_task==full.plan.processor_for_task)
            test::identical(full,base,a.plan,sim);
        check(a.plan.completed_trials==full.completed_trials,"unexpected trial budget");
        save(name,a.plan.plan,sim,a.plan.completed_trials,&a);
    }
    // Observe all score alternatives on the same Full trajectory. Force one
    // move only for a positive joint/risk recommendation, then finish with Full.
    auto common=schedule(g,p,net,costs,{true,true},true);
    test::identical(full,base,common.plan,replay(common.plan.plan));
    auto narrow=schedule(g,p,net,costs,{false,true},true);
    test::identical(full,base,narrow.plan,replay(narrow.plan.plan));
    std::size_t legacy=0;
    for (const auto& d:common.decisions) {
        if (!d.extended) {
            const auto& a=narrow.decisions.at(legacy++);
            check(a.x==d.x && a.join==d.join && a.keep==d.keep && a.move==d.move &&
                  a.s0==d.s0 && a.s1==d.s1 && a.q0==d.q0 && a.q1==d.q1,"changed original pair");
        }
        std::optional<double> moved;
        if (d.moved() || d.q1<d.q0) {
            auto forced=schedule(g,p,net,costs,{true,false},false,d.x);
            moved=replay(forced.plan.plan).makespan_s;
        }
        out.decisions.row(c.name,"prefix",d.x,d.join,d.keep,d.move,d.extended,d.x0,d.x1,
                          d.j0,d.j1,d.q0,d.q1,d.r0.pinned,d.r0.finish,d.r1.finish,d.s0,d.s1,d.moved());
        out.prefix.row(c.name,d.x,d.join,d.extended,d.x1<d.x0,d.j1<d.j0,d.q1<d.q0,
                       d.moved(),base.makespan_s,moved);
    }
    check(legacy==narrow.decisions.size(),"lost original pair");
}

void time_pairs(std::vector<Sample>& data,const fs::path& dir,int phase) {
    using Clock=std::chrono::steady_clock;
    using Ns=std::chrono::nanoseconds;
    using Pair=std::pair<std::string,std::string>;
    std::vector<Pair> contrasts{{"joint","risk"},{"wide","both"},{"joint","wide"},
                                {"full","both"},{"full","joint"}};
    Csv out(dir/("time"+std::to_string(phase)+".csv"),"case,phase,a,b,round,order,a_ns,b_ns");
    std::mt19937 rng(890600+phase);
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
            if (name=="full") return measure([&]{return FullTcaHeftScheduler{}.schedule(c.dag,c.ps,c.net,cost);},
                                               [](const auto& r)->const auto&{return r.plan;});
            auto policy=std::find_if(policies.begin(),policies.end(),[&](auto& x){return x.first==name;});
            if (policy==policies.end()) throw std::logic_error("unknown method");
            return measure([&]{return schedule(c.dag,c.ps,c.net,cost,policy->second);},
                           [](const auto& r)->const auto&{return r.plan.plan;});
        };
        std::shuffle(contrasts.begin(),contrasts.end(),rng);
        for (const auto& [a,b]:contrasts) {
            once(a);
            once(b);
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
} // namespace study89

int main(int argc,char** argv) try {
    using namespace study89;
    if (argc<3) throw std::invalid_argument("mode directory [public]");
    std::string mode=argv[1];
    fs::path dir=argv[2];
    fs::create_directories(dir);
    bool demo=mode=="demo", dev=demo || mode=="development";
    if (!dev && argc!=4) throw std::invalid_argument("need public directory");
    auto data=dev ? development(demo) : matrix(argv[3]);
    if (dev || mode=="catalog") catalog(data,dir);
    if (mode=="catalog") return 0;
    if (mode=="1" || mode=="2") time_pairs(data,dir,mode=="1"?1:2);
    else if (dev || mode=="audit") {
        Files files(dir);
        for (const auto& s:data) {
            try { audit(s.c,files); }
            catch (const std::exception& e) {
                throw std::runtime_error(s.c.name+": "+e.what());
            }
        }
        files.close();
    } else throw std::invalid_argument("unknown mode");
    std::cout<<mode<<" "<<data.size()<<" cases\n";
    return 0;
} catch (const std::exception& e) { std::cerr<<e.what()<<'\n'; return 1; }
