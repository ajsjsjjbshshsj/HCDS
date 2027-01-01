#include "seven.h"
#include "matrix812.h"
#include "compare_schedules.h"
#include "hcds/simulator.h"
#include <iostream>
using namespace hcds;
using namespace hcds::look;
using namespace hcds::look::seven;
using test::check;

void risk_test() {
    std::vector<Service> entries{{4,7,{4,0,1,0,0}},{9,10,{2,0,3,0,0}},{7,9,{1,0,2,0,0}}};
    check(overtaking(entries)==3,"one early booking, two displaced requests");
    entries={{0,3,{0,1,2,0,0}},{3,4,{0,0,2,0,0}}};
    check(overtaking(entries)==3,"same-time tie break");
    entries={{0,3,{0,0,1,0,0}},{4,7,{1,1,2,0,0}}};
    check(overtaking(entries)==0,"pure waiting");
    std::array<Audit,Count> bank{};
    for (auto& a:bank) a.planned=10;
    check(choose(bank,false)==Full,"tie by label");
    bank[Wave].planned=9;
    bank[Wave].risk=4;
    bank[Serial].planned=9.2;
    check(choose(bank,true)==Wave && choose(bank,false)==Serial,"risk versus zero");
    check(choose(bank,false,false,true)==Wave && choose(bank,true,true,false)==Serial,"removal");
}

void deadline_test() {
    Dag g;
    for (int i=0;i<4;++i) g.add_task(1,1);
    g.add_dependency(0,1,1);
    g.add_dependency(0,2,1);
    g.add_dependency(2,3,1);
    auto d=deadlines(g,g.topological_order(),{1,2,3,4},10);
    check(d[0]>=3 && d[0]<3.0000000001 && d[1]==10 && d[2]>=6,"longest suffix");
    check(4>d[0] && 4<10,"suffix can exclude before prefix");
    // Forward sums may round down. A witness for equality must never be lost.
    for (int i=-40;i<=40;++i) {
        double x=std::ldexp(.1,i), y=std::ldexp(.2,i), z=std::ldexp(.7,i);
        auto limits=deadlines(g,g.topological_order(),{1,x,y,z},(x+y)+z);
        check(limits[0]>=x && limits[2]>=x+y,"rounded tie");
    }
    check(deadlines(g,g.topological_order(),{1,2,3,4},1)[0]==0,"tiny incumbent");
}

void fallback_test() {
    auto c=step6::cluster(4,true);
    c.dag.add_task(128,2);
    c.dag.add_task(32,2);
    c.dag.add_dependency(0,1,0);
    auto run=[&](){
        auto a=seven::schedule(c.dag,c.ps,c.net,c.costs(),Mode::Suffix);
        check(!a.enabled && !a.rounds[Full].stop && !a.rounds[Wave].excluded,"must disable");
    };
    run();
    c.dag.add_task(1e-30,2);
    c.dag.add_dependency(2,1,1);
    check(!certified(c.dag,c.ps,c.net),"unsafe time scale");
    c.dag={};
    c.dag.add_task(100,1);
    c.dag.add_task(100,1);
    c.dag.add_dependency(0,1,1);
    c.net={};
    for (int i=0;i<4;++i) c.net.add_node(std::to_string(i));
    run();
}

void exercise(study89::Case& c,bool expect_wave,std::array<int,4>& counts) {
    auto costs=c.costs();
    std::array<Plan,6> ref;
    for (int i=0;i<6;++i)
        ref[i]=make(c.dag,c.ps,c.net,costs,std::array<Order,3>{Order::Rank,Order::Topo,Order::Wave}[i%3],
                    i<3?Model::None:Model::Queue);
    auto full=seven::schedule(c.dag,c.ps,c.net,costs,Mode::Complete,&ref);
    auto open=seven::schedule(c.dag,c.ps,c.net,costs,Mode::Open,&ref);
    check(full.enabled && choose(full.rounds,false)==full.winner && choose(full.rounds,true)==open.winner,
          "unpruned bank");
    if (expect_wave) {
        check(open.winner==Wave && full.winner==Wave,"lost pure wave");
        auto old=solve(c.dag,c.ps,c.net,costs,Engine::Fast);
        auto m=[&](auto& x){return Simulator{}.run(c.dag,c.ps,c.net,x.plan).makespan_s;};
        check(m(full)<m(old),"old regression");
        std::cout<<m(old)<<" -> "<<m(full)<<" s\n";
    }
    for (auto mode:{Mode::Slot,Mode::Prefix,Mode::Both,Mode::Suffix,Mode::OpenSuffix}) {
        auto a=seven::schedule(c.dag,c.ps,c.net,costs,mode,&ref);
        const auto& base=mode==Mode::OpenSuffix?open:full;
        check(a.winner==base.winner && a.plan.processor_for_task==base.plan.processor_for_task &&
              a.plan.execution_order==base.plan.execution_order,"plan equivalence");
        test::identical_replay(Simulator{}.run(c.dag,c.ps,c.net,a.plan),
                               Simulator{}.run(c.dag,c.ps,c.net,base.plan));
        for (auto& r:a.rounds) {
            counts[0]+=r.excluded>0;
            counts[1]+=r.stop==1;
            counts[2]+=r.stop==2;
            counts[3]+=r.stop==2 && r.planned<=r.incumbent;
        }
    }
}

void cases(bool regression) {
    std::array<int,4> counts{};
    if (regression) {
        for (auto i:{0u,2u,25u}) {
            auto c=step6::cluster(8,true);
            c.dag=research810::generate(1000+i,false);
            c=step6::scale(c,(i%8<4?1:5)/step6::measured_ccr(c));
            exercise(c,true,counts);
        }
    } else {
        for (bool rack:{false,true}) for (unsigned i=0;i<8;++i) {
            auto c=step6::cluster(4,rack);
            c.dag=research810::generate(1000+i,i%2!=0);
            c=step6::scale(c,5/step6::measured_ccr(c));
            exercise(c,false,counts);
        }
        for (int k:counts) check(k>0,"missed cutoff level");
    }
}

int main(int argc,char** argv) try {
    if (argc!=2) return 1;
    std::string t=argv[1];
    if (t=="risk") risk_test();
    else if (t=="deadline") deadline_test();
    else if (t=="fallback") fallback_test();
    else if (t=="regression" || t=="differential") cases(t=="regression");
    else return 1;
    return 0;
} catch(const std::exception& e) { std::cerr<<e.what()<<'\n'; return 1; }
