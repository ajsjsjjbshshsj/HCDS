#include "gates.h"
#include "../bounds815/matrix815.h"
#include "compare_schedules.h"
#include "hcds/simulator.h"
#include <cmath>
#include <iostream>

using namespace hcds;
using namespace hcds::look;
using namespace hcds::look::adaptive;
using test::check;

void threshold() {
    check(gates::use_join(2,8,16,16),"fork boundary");
    check(!gates::use_join(2,9,16,16),"ceil threshold");
    check(gates::use_join(0,10,6,16),"tight boundary");
    check(!gates::use_join(0,10,std::nextafter(6.,7.),16),"loose deadline");
}

void multihop() {
    TcaHeftResult s;
    s.reservations={{0,1,0,1,{0,1},{0},{{0,2,3,0}}}};
    std::size_t scanned=0;
    s.predicted_makespan=18;
    check(!gates::use_seal(16,s,scanned) && scanned==1,"one hop");
    s.reservations.push_back({1,3,0,1,{0,1,2},{0,1},{{0,2,3,0},{1,3,4,0}}});
    check(gates::use_seal(16,s,scanned) && scanned==2,"two hops");
    s.predicted_makespan=17;
    check(!gates::use_seal(16,s,scanned) && !scanned,"strict margin");
    s.predicted_makespan=std::nextafter(17.,18.);
    check(gates::use_seal(16,s,scanned),"next margin");
}

void compare(const Dag& g,const ProcessorSet& ps,const NetworkTopology& net,
             const StaticCommunicationCosts& costs,bool enabled,std::size_t* coverage=nullptr) {
    std::array<Plan,6> ref;
    for (int i=0;i<6;++i)
        ref[i]=make(g,ps,net,costs,std::array<Order,3>{Order::Rank,Order::Topo,Order::Wave}[i%3],
                    i<3?Model::None:Model::Queue);
    const auto full=repair::schedule(g,ps,net,costs,repair::Mode::All,&ref);
    for (std::size_t j=0;j<9;++j) {
        gates::Record report;
        auto a=gates::schedule(g,ps,net,costs,gates::grid[j],&ref,&report);
        check(a.enabled==enabled && a.winner==full.winner &&
              a.plan.processor_for_task==full.plan.processor_for_task &&
              a.plan.execution_order==full.plan.execution_order,"selection");
        test::identical_replay(Simulator{}.run(g,ps,net,full.plan),Simulator{}.run(g,ps,net,a.plan));
        for (std::size_t k=0;k<6;++k) {
            auto& r=a.rounds[k];
            auto& v=report.gate[k];
            check(!r.stop || full.rounds[k].score>r.incumbent,"lost tie");
            check(v.eligible_s==(enabled && r.stop!=3 && r.stop!=4),"reach");
            check(v.seal || (!report.proof[k].checks && r.stop!=5),"disabled proof");
            if (!enabled) check(!v.join && !v.seal && !r.stop && !r.excluded,"fallback");
            if (j==8 && coverage) {
                ++coverage[v.join];
                if (v.eligible_s) ++coverage[2+v.seal];
            }
        }
    }
}

void small(bool zero) {
    auto c=step6::cluster(4,true);
    c.dag.add_task(32,2);
    c.dag.add_task(64,2);
    c.dag.add_dependency(0,1,zero?0:128);
    compare(c.dag,c.ps,c.net,c.costs(),!zero);
    if (!zero) {
        auto a=gates::schedule(c.dag,c.ps,c.net,c.costs(),gates::grid.back());
        check(a.winner==Full && a.rounds[Full].score==a.rounds[Serial].score,"canonical tie");
    }
}

void differential() {
    std::size_t coverage[4]{};
    for (auto& row:research815::matrix()) {
        auto& c=row.c;
        if (row.seed%100>=4) continue;
        compare(c.dag,c.ps,c.net,c.costs(),true,coverage);
    }
    for (auto n:coverage) check(n>0,"gate coverage");
}

int main(int argc,char** argv) try {
    if (argc!=2) return 1;
    std::string name=argv[1];
    if (name=="threshold") threshold();
    else if (name=="multihop") multihop();
    else if (name=="fallback") small(true);
    else if (name=="ties") small(false);
    else if (name=="differential") differential();
    else return 1;
    return 0;
} catch(const std::exception& e) {std::cerr<<e.what()<<'\n';return 1;}
