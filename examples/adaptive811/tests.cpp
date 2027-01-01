#include "adaptive.h"
#include "cases.h"
#include "compare_schedules.h"
#include "hcds/simulator.h"
#include <iostream>
using namespace hcds;
using namespace hcds::look;
using namespace hcds::look::adaptive;
using test::check;
using study89::Case;

static Case simple() {
    auto c=step6::cluster(4,true);
    c.dag.add_task(128,2);
    c.dag.add_task(32,8);
    c.dag.add_dependency(0,1,100000);
    return c;
}

static void gate() {
    check(premium(0,0,0,Gate::Pressure)==0,"zero delay");
    check(premium(20,4,20,Gate::Pressure)==.20*(4./40),"pressure fraction");
    check(premium(2,20,20,Gate::Pressure)==.20*(20./22),"pressure");
    Batch a;
    for (auto& r:a.logs) {r.planned=120; r.tasks=1;}
    a.logs[RankQ].planned=100;
    check(select(a,Gate::Fixed,true,false)==Full,"strict tie");
    check(select(a,Gate::Pressure,true,false)==RankQ,"low exposure");
    a.logs[RankQ].planned=115;
    a.logs[RankQ].service=a.logs[RankQ].exposure=100;
    check(select(a,Gate::Pressure,true,false)==Full,"high exposure");
    a.logs[Serial].planned=99;
    check(select(a,Gate::Pressure,true,false)==Serial,"serial alternative");
    bool invalid=false;
    try {premium(1,2,1,Gate::Pressure);} catch (const std::invalid_argument&) {invalid=true;}
    check(invalid,"invalid pressure");
}

static void local() {
    auto c=simple();
    auto x=serial(c.dag,c.ps);
    check(x.time==40 && x.plan.processor_for_task==std::vector<ProcessorId>({2,2}),"common memory");
    auto sim=Simulator{}.run(c.dag,c.ps,c.net,x.plan);
    check(x.time==sim.makespan_s && sim.transfers.empty(),"local time");
    c.dag.add_task(1,100);
    bool bad=false;
    try {serial(c.dag,c.ps);} catch (const std::domain_error&) {bad=true;}
    check(bad,"infeasible task");
}

static void cross(bool rack) {
    std::size_t stops=0,excluded=0;
    for (int i=0;i<6;++i) {
        auto c=step6::cluster(4,rack);
        if (i%2) study89::general(c,890100+i);
        else study89::sync(c,i,890200+i);
        auto costs=c.costs();
        std::array<Plan,6> ref;
        for (int j=0;j<6;++j) ref[j]=make(c.dag,c.ps,c.net,costs,
            std::array<Order,3>{Order::Rank,Order::Topo,Order::Wave}[j%3],j<3?Model::None:Model::Queue);
        auto a=solve(c.dag,c.ps,c.net,costs,Engine::Plain,&ref);
        check(a.certified && select(a,Gate::Pressure,true,false)==a.best,"winner");
        auto old=Simulator{}.run(c.dag,c.ps,c.net,a.plan);
        for (auto engine:{Engine::Cache,Engine::Cut,Engine::Fast}) {
            auto b=solve(c.dag,c.ps,c.net,costs,engine,&ref);
            check(a.best==b.best && a.plan.execution_order==b.plan.execution_order,"changed plan");
            test::identical_replay(old,Simulator{}.run(c.dag,c.ps,c.net,b.plan));
            for (auto& t:b.logs) {
                stops+=t.stopped;
                excluded+=t.excluded;
                if (t.stopped) check(t.planned>t.incumbent,"strict prefix cutoff");
            }
        }
    }
    check(stops && excluded,"both screens exercised");
}

static void fallback() {
    auto c=simple();
    c.net={};
    for (int i=0;i<4;++i) c.net.add_node(std::to_string(i));
    check(!certified(c.dag,c.ps,c.net),"unreachable endpoints");
    c.dag={};
    c.dag.add_task(0,2);
    check(!certified(c.dag,c.ps,c.net),"zero duration");
    auto out=solve(c.dag,c.ps,c.net,c.costs(),Engine::Fast);
    check(out.best==Full && out.logs[Full].trials==4 && !out.certified,"full fallback");
    c=simple();
    c.dag.add_task(1e-30,2);
    check(!certified(c.dag,c.ps,c.net),"unsafe time range");
}

int main(int argc,char** argv) try {
    std::string arg=argc>1?argv[1]:"";
    if (arg=="margin") gate();
    else if (arg=="serial") local();
    else if (arg=="direct") cross(false);
    else if (arg=="rack") cross(true);
    else if (arg=="fallback") fallback();
    else throw std::invalid_argument("test case");
    return 0;
} catch (const std::exception& e) {std::cerr<<e.what()<<'\n';return 1;}
