#include "order.h"
#include "cases.h"
#include "compare_schedules.h"
#include "hcds/placement_controls.h"
#include "hcds/simulator.h"
#include <iostream>

using namespace hcds;
using namespace hcds::look;
using test::check;
using study89::Case;

static Case join(bool relay=false,double bytes=6) {
    Case c;
    c.net.add_node("fast");
    c.net.add_node("receiver");
    if (relay) {
        c.net.add_node("switch");
        c.net.add_link(0,2,6,0);
        c.net.add_link(2,1,1.2,0);
    } else c.net.add_link(0,1,1,0);
    c.net.add_link(1,0,1,0);
    c.ps.add_processor(10,10,0);
    c.ps.add_processor(1,20,1);
    for (int i=0;i<2;++i) c.dag.add_task(10,10);
    c.dag.add_task(1,20);
    for (int i=0;i<2;++i) c.dag.add_dependency(i,2,bytes);
    return c;
}
static Plan plan(const Case& c,Model m,Order o=Order::Wave) {
    return make(c.dag,c.ps,c.net,c.costs(),o,m);
}
static SimulationResult simulate(const Case& c,const TcaHeftResult& s) {
    return Simulator{}.run(c.dag,c.ps,c.net,s.plan);
}
static void gather(bool relay) {
    auto c=join(relay);
    auto a=plan(c,Model::Transit);
    auto b=plan(c,Model::Queue);
    check(a.probes==4 && b.probes==4 && !a.delayed && b.delayed==1,"hypothesis isolation");
    auto& y=b.choices.at(1);
    check(y.eft==0 && y.chosen==1 && y.base_finish==2 && y.finish==10,"EFT counterexample");
    check(y.base_score==(relay?13:14) && y.score==11,"future path accumulation");
    check(a.choices.at(1).base_score==9 && a.choices.at(1).chosen==0,"independent transit");
    check(b.schedule.reservations.size()==1 && b.schedule.reservations[0].hops.size()==(relay?2u:1u),
          "hypothetical transfer leaked");
    check(simulate(c,b.schedule).makespan_s==11 && simulate(c,a.schedule).makespan_s==(relay?13:14),
          "end-to-end join");
}
static void ranks() {
    auto c=join();
    c.dag.add_task(1,10);
    c.dag.add_task(1,10);
    check(wave(c.dag,c.ps)==std::vector<TaskId>({3,4,0,1,2}),"short first with stable ties");
    c.dag.add_dependency(2,0,1);
    bool rejected=false;
    try {wave(c.dag,c.ps);} catch(const std::runtime_error&) {rejected=true;}
    check(rejected,"cycle not rejected");
}
static void guard() {
    check(select_plan({12,10,11},true)==0,"margin tie");
    check(select_plan({12,10,10},false)==1,"first minimum");
    check(select_plan({12,9,9},true)==1,"strict margin");
    check(select_plan({0,0},true)==0,"zero");
    for (auto v:{-1.,std::numeric_limits<double>::infinity()}) {
        bool bad=false;
        try {select_plan({10,v},true);} catch(const std::invalid_argument&) {bad=true;}
        check(bad,"invalid planning time");
    }
    auto c=join();
    auto e=ensemble(c.dag,c.ps,c.net,c.costs(),Model::Queue,true);
    check(e.index==3 && e.trials==30 && e.delayed==3,"budget and chosen order");
    check(simulate(c,e.winner.schedule).makespan_s==11,"selected plan");
}
static void controls() {
    for (bool rack:{false,true}) for (unsigned i=0;i<4;++i) {
        auto c=step6::cluster(4,rack);
        study89::general(c,890105+i);
        auto full=FullTcaHeftScheduler{}.schedule(c.dag,c.ps,c.net,c.costs());
        auto topo=full_topological_control(c.dag,c.ps,c.net,c.costs());
        auto rank=plan(c,Model::None,Order::Rank);
        auto fifo=plan(c,Model::None,Order::Topo);
        test::identical(full,simulate(c,full),rank.schedule,simulate(c,rank.schedule));
        test::identical(topo,simulate(c,topo),fifo.schedule,simulate(c,fifo.schedule));
        auto a=plan(c,Model::Queue),b=plan(c,Model::Queue);
        test::identical(a.schedule,simulate(c,a.schedule),b.schedule,simulate(c,b.schedule));
        check(a.schedule.completed_trials==full.completed_trials,"single pass budget");
    }
}
static void local() {
    auto c=join(false,0);
    auto a=plan(c,Model::Queue);
    check(!a.delayed && a.schedule.reservations.empty(),"zero edges");
    c.dag={};
    c.dag.add_task(1,20);
    c.dag.add_task(1,20);
    c.dag.add_dependency(0,1,100);
    auto b=plan(c,Model::Queue);
    check(!b.delayed && b.schedule.reservations.empty() && b.choices.at(0).score==2,"local edge");
}
int main(int argc,char** argv) try {
    std::string t=argc==2?argv[1]:"";
    if (t=="path") gather(false);
    else if (t=="relay") gather(true);
    else if (t=="order") ranks();
    else if (t=="margin") guard();
    else if (t=="controls") controls();
    else if (t=="local") local();
    else throw std::invalid_argument("unknown test");
    return 0;
} catch (const std::exception& e) {std::cerr<<e.what()<<'\n'; return 1;}
