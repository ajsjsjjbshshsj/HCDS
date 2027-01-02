#include "bounds.h"
#include "../repair814/matrix814.h"
#include "compare_schedules.h"
#include "hcds/simulator.h"
#include <iostream>

using namespace hcds;
using namespace hcds::look;
using namespace hcds::look::adaptive;
using repair::Mode;
using test::check;

void cascade() {
    Dag g;
    for (auto w:{1,2,4,2,4,1}) g.add_task(w,1);
    g.add_dependency(0,5,3);
    g.add_dependency(1,3,1);
    g.add_dependency(2,4,1);
    ProcessorSet ps;
    for (auto host:{0,0,1,2,2,1}) ps.add_processor(1,1,host);
    NetworkTopology net;
    for (int i=0;i<3;++i) net.add_node(std::to_string(i));
    net.add_link(0,1,1,0);
    net.add_link(1,2,1,0);
    TcaHeftResult s;
    s.plan={{0,1,2,3,4,5},{{0},{1},{2},{3},{4},{5}}};
    s.start_times={0,0,0,4,5,6};
    s.finish_times={1,2,4,6,9,7};
    s.predicted_makespan=9;
    s.reservations={{1,3,0,1,{0,1,2},{0,1},{{0,2,3,0},{1,3,4,0}}},
                    {2,4,0,1,{1,2},{1},{{1,4,5,0}}},
                    {0,5,0,3,{0,1},{0},{{0,3,6,2}}}};
    repair::History h;
    auto q=repair::predict(g,ps,net,s,&h);
    check(q.stable && h.size()==2 && h[0].end==11 && h[0].dirty==1 &&
          h[0].drops==1 && !h[1].drops && q.end==9,"downstream reversal");
    bounds::Evidence cut{},tie{},once{};
    auto rejected=bounds::evaluate(g,ps,net,s,8,bounds::options(7),cut);
    auto retained=bounds::evaluate(g,ps,net,s,9,bounds::options(7),tie);
    auto approx=bounds::evaluate(g,ps,net,s,8,bounds::options(8),once);
    check(rejected.stopped && cut.watermark==4 && cut.lower==9 && cut.sweeps==1,"strict proof");
    check(!retained.stopped && retained.time==9 && tie.sweeps==2,"do not lose tie");
    check(!approx.stopped && approx.time==9 && once.sweeps==2,"cap");
    check(q.end==Simulator{}.run(g,ps,net,s.plan).makespan_s,"fixed mapping");
    // Simultaneous corrected arrival at the second link, sender 1 wins.
    g={};
    for (auto w:{1,2,5,2,4,1}) g.add_task(w,1);
    g.add_dependency(0,5,3); g.add_dependency(1,3,1); g.add_dependency(2,4,1);
    s.finish_times[2]=5;
    s.reservations[1].hops[0]={1,5,6,0};
    s.start_times[4]=6; s.finish_times[4]=10; s.predicted_makespan=10;
    q=repair::predict(g,ps,net,s,&h);
    check(q.end==11 && h.size()==1 && Simulator{}.run(g,ps,net,s.plan).makespan_s==11,"tie");
    s.plan.execution_order[0].push_back(0);
    bool cycle=false;
    try {repair::predict(g,ps,net,s);} catch(const std::logic_error&) {cycle=true;}
    check(cycle,"invalid slot cycle");
}

void volume_test() {
    for (int scale:{-30,0,30}) {
        auto a=std::ldexp(.1,scale), b=std::ldexp(.2,scale), c=std::ldexp(.7,scale);
        double bound=(a+b)+c, value=0;
        for (auto w:{c,b,a}) value=repair::volume(value,w,bound);
        check(value<=bound && repair::volume(value,a,bound)>bound,"rounding or overload");
        check(repair::volume(0,std::nextafter(bound,INFINITY)-bound,bound)==0,"tiny service");
    }
}

void fallback() {
    auto c=step6::cluster(4,true);
    c.dag.add_task(32,2); c.dag.add_task(64,2);
    c.dag.add_dependency(0,1,0);
    auto a=bounds::schedule(c.dag,c.ps,c.net,c.costs(),bounds::options(7));
    check(!a.enabled && !a.rounds[Full].stop && !a.rounds[Wave].excluded,"precheck");
    Dag g;
    g.add_task(0,1);
    TcaHeftResult s;
    s.start_times={0}; s.finish_times={0};
    check(!repair::predict(g,c.ps,c.net,s).stable,"zero duration");
}

void exercise(bool regression) {
    int count=0;
    std::size_t early=0,saturated=0,stops=0;
    for (auto& row:research814::matrix()) {
        auto& c=row.c;
        if (regression && c.name!="general_814101_rack_p4" &&
            c.name!="general_814109_rack_p4" && c.name!="sync_814230_rack_p8") continue;
        if (!regression && count==12) break;
        ++count;
        auto cost=c.costs();
        std::array<Plan,6> ref;
        for (int i=0;i<6;++i)
            ref[i]=make(c.dag,c.ps,c.net,cost,std::array<Order,3>{Order::Rank,Order::Topo,Order::Wave}[i%3],
                        i<3?Model::None:Model::Queue);
        auto a=repair::schedule(c.dag,c.ps,c.net,cost,Mode::All,&ref);
        for (int j=0;j<9;++j) {
            bounds::Proofs proof{};
            auto b=bounds::schedule(c.dag,c.ps,c.net,cost,bounds::options(j),&ref,&proof);
            if (j==8) {
                if (c.name=="general_814109_rack_p4")
                    check(b.winner==RankQ && a.winner==Wave,"one correction must still miss wave");
                continue;
            }
            check(a.winner==b.winner && a.plan.processor_for_task==b.plan.processor_for_task &&
                  a.plan.execution_order==b.plan.execution_order,"winner drift");
            test::identical_replay(Simulator{}.run(c.dag,c.ps,c.net,a.plan),
                                   Simulator{}.run(c.dag,c.ps,c.net,b.plan));
            for (std::size_t k=0;k<6;++k) {
                const auto& e=proof[k];
                const auto& r=b.rounds[k];
                early+=e.early; saturated+=e.saturated;
                if (r.stop==5) {
                    ++stops;
                    check(e.lower>r.incumbent && e.lower<=a.rounds[k].score,"invalid lower bound");
                }
            }
            if (j==7 && c.name=="general_814101_rack_p4") {
                check(proof[Wave].checks && !b.rounds[Wave].stop,"overrun can recover");
                check(b.rounds[TopoQ].stop==5 && proof[TopoQ].sweeps==3,"stop mid-repair");
            }
        }
    }
    check(count==(regression?3:12) && early && saturated && stops,"coverage");
}

int main(int argc,char** argv) try {
    if (argc!=2) return 1;
    std::string key=argv[1];
    if (key=="seal") cascade();
    else if (key=="bracket") volume_test();
    else if (key=="fallback") fallback();
    else if (key=="regression" || key=="differential") exercise(key=="regression");
    else return 1;
    return 0;
} catch(const std::exception& e) {std::cerr<<e.what()<<'\n';return 1;}
