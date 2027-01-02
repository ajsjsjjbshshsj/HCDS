#include "scheduler.h"
#include "../diverse812/matrix812.h"
#include "compare_schedules.h"
#include "hcds/simulator.h"
#include <iostream>

using namespace hcds;
using namespace hcds::look;
using namespace hcds::look::critical;
using test::check;

void projection() {
    Dag g;
    for (auto work:{1,2,1,5,1}) g.add_task(work,1);
    g.add_dependency(0,2,3);
    g.add_dependency(1,3,1);
    ProcessorSet ps;
    for (int i=0;i<4;++i) ps.add_processor(1,1,i/2);
    NetworkTopology net;
    net.add_node("A"); net.add_node("B"); net.add_link(0,1,1,0);
    TcaHeftResult s;
    s.plan={{0,1,2,3,3},{{0},{1},{2},{3,4}}};
    s.start_times={0,0,6,3,8};
    s.finish_times={1,2,7,8,9};
    s.predicted_makespan=9;
    s.reservations={{1,3,0,1,{0,1},{0},{{0,2,3,0}}},
                    {0,2,0,3,{0,1},{0},{{0,3,6,2}}}};
    auto q=project(g,ps,net,s);
    check(q.end==11 && q.slot_edges==1 && !q.inversions,"request order plus slot");
    check(project(g,ps,net,s,View::NoSlot).end==10,"slot sensitivity");
    check(project(g,ps,net,s,View::NoLink).end==9,"link sensitivity");
    check(Simulator{}.run(g,ps,net,s.plan).makespan_s==q.end,"stable order certificate");
    // Equal request time, opposite reservation order. Sender 0 goes first.
    g={};
    for (auto work:{2,2,1,5,1}) g.add_task(work,1);
    g.add_dependency(0,2,3); g.add_dependency(1,3,1);
    s.finish_times[0]=2;
    s.reservations[1].hops[0].waiting_time_s=1;
    check(project(g,ps,net,s).end==12,"source tie break");
}

void guard() {
    std::array<seven::Audit,Count> a{};
    for (auto& r:a) r.planned=100;
    Bank b{};
    check(critical::choose(a,b,Guard::Critical)==Full,"canonical tie");
    b[Full]={99,2,0,1};
    check(critical::choose(a,b,Guard::Critical)==Full && critical::choose(a,b,Guard::Any)==Serial,
          "only off-chain descents");
    b[Full].critical=1;
    check(critical::choose(a,b,Guard::Critical)==Serial && critical::choose(a,b,Guard::Off)==Full,
          "residual risk");
    a[Serial].planned=100*1.025;
    check(critical::choose(a,b,Guard::Critical)==Full,"strict margin");
    a[Serial].planned=std::nextafter(a[Serial].planned,0.);
    check(critical::choose(a,b,Guard::Critical)==Serial,"one ulp inside");
    b[Full].end=111;
    check(critical::choose(a,b,Guard::Critical)==Topo,"re-evaluate winner");
}

void fallback() {
    auto c=step6::cluster(4,true);
    c.dag.add_task(128,2); c.dag.add_task(32,2);
    c.dag.add_dependency(0,1,0);
    auto a=critical::schedule(c.dag,c.ps,c.net,c.costs(),true);
    check(!a.enabled && !a.rounds[Full].stop && !a.rounds[Wave].excluded,"cannot certify");
}

void exercise(bool regression) {
    std::size_t checked=0,stops=0,critical_count=0,slots=0;
    for (auto& row:research812::matrix()) {
        auto& c=row.c;
        bool wave=c.name=="general_812134_direct_p4";
        bool single=c.name=="general_812112_rack_p8";
        if (regression ? !wave && !single : checked>=12) continue;
        auto costs=c.costs();
        std::array<Plan,6> ref;
        for (int i=0;i<6;++i) {
            ref[i]=make(c.dag,c.ps,c.net,costs,std::array<Order,3>{Order::Rank,Order::Topo,Order::Wave}[i%3],
                        i<3?Model::None:Model::Queue);
            auto& s=ref[i].schedule;
            auto q=project(c.dag,c.ps,c.net,s);
            critical_count+=q.critical;
            slots+=q.slot_edges;
            if (!q.inversions)
                check(q.end==Simulator{}.run(c.dag,c.ps,c.net,s.plan).makespan_s,"stable projection");
        }
        auto a=critical::schedule(c.dag,c.ps,c.net,costs,false,&ref);
        auto b=critical::schedule(c.dag,c.ps,c.net,costs,true,&ref);
        for (auto& x:b.rounds) stops+=x.stop!=0;
        check(a.winner==b.winner && a.plan.processor_for_task==b.plan.processor_for_task &&
              a.plan.execution_order==b.plan.execution_order,"pruning changed plan");
        test::identical_replay(Simulator{}.run(c.dag,c.ps,c.net,a.plan),
                               Simulator{}.run(c.dag,c.ps,c.net,b.plan));
        if (wave) check(a.winner==Wave && a.rounds[Wave].score==1350.408203125,"wave recovery");
        if (single) check(a.winner==Serial && a.rounds[WaveQ].score==1269.22314453125,"serial recovery");
        ++checked;
    }
    check(checked==(regression?2u:12u) && stops && critical_count && slots,"coverage");
}

int main(int argc,char** argv) try {
    if (argc!=2) return 1;
    std::string name=argv[1];
    if (name=="projection") projection();
    else if (name=="guard") guard();
    else if (name=="fallback") fallback();
    else if (name=="regression" || name=="differential") exercise(name=="regression");
    else return 1;
    return 0;
} catch(const std::exception& e) {std::cerr<<e.what()<<'\n';return 1;}
