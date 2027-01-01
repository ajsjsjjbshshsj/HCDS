#include "placement.h"
#include "step51_cases.h"
#include "step6_cases.h"
#include "compare_schedules.h"
#include "hcds/simulator.h"
#include <iostream>
#include <cmath>
using namespace hcds;
using namespace hcds::quality;
using test::check;
using step45::Case;

static Result run(const Case& c,Policy policy={}) {
    return schedule(c.dag,c.ps,c.net,c.costs(),policy);
}
static double end_time(const Case& c,const Result& r) {
    return Simulator{}.run(c.dag,c.ps,c.net,r.plan.plan).makespan_s;
}
static void slots() {
    IntervalCalendar s;
    s.insert(2,5);
    s.insert(7,9);
    check(fluid_finish(s,{{0,2},{0,2}})==7,"reuse of one gap");
    check(fluid_finish(s,{{6,3},{1,2}})==11,"two releases");
    check(fluid_finish(s,{{3,1},{5,1}})==7,"release in blocked slot");
    check(fluid_finish(s,{{0,4}})==7 && s.find_earliest(0,4).second==13,"fragmentation");
    auto c=step51::boundary(step51::Boundary::Suffix);
    auto old=run(c);
    auto safe=run(c,{false,true});
    check(old.decisions.size()==1 && safe.decisions.size()==1,"slot pair");
    auto& d=safe.decisions[0];
    check(d.q0==13 && d.q1==11 && d.r0.finish==6 && d.r1.finish==15,"unplaced Y");
    check(!d.moved() && end_time(c,old)==15 && end_time(c,safe)==13,"suffix reversal");
    c.dag.add_task(4,100);
    auto both=run(c,{false,true}).decisions.at(0);
    check(both.r1.pinned==2 && both.r1.finish==19,"sum two pinned jobs");
    c.dag.add_dependency(5,6,0);
    auto chain=run(c,{false,true});
    check(chain.plan.plan.processor_for_task[6]==0,"dependent pinned job");
    auto alt=step45::competition(true,3,24);
    alt.dag.add_task(4,10);
    check(run(alt,{false,true}).decisions.at(0).r0.pinned==0,"alternative processor");
}
static void controls() {
    for (int w=12;w<=27;w+=3) {
        auto c=step45::competition(true,3,w);
        for (bool wide:{false,true}) {
            for (bool risk:{false,true}) {
                auto r=run(c,{wide,risk});
                check(r.decisions.size()==1 && r.projections==2 && !r.decisions[0].extended,
                      "changed original trigger");
                check(r.decisions[0].moved()==(w>18),"joint ties keep");
            }
            check(!run(c,{wide,false,PlacementRule::XOnly}).decisions.at(0).moved(),"X");
            check(run(c,{wide,false,PlacementRule::JoinOnly}).decisions.at(0).moved(),"J");
        }
    }
    auto c=step45::competition(true,3,24);
    bool failed=false;
    try { schedule(c.dag,c.ps,c.net,c.costs(),{},false,0); }
    catch (const std::invalid_argument&) { failed=true; }
    check(failed,"force must be available");
}
static void triggers() {
    auto c=step45::competition(true,3,24);
    c.net={};
    for (auto s:{"source","target","switch"}) c.net.add_node(s);
    c.net.add_link(0,2,8./7,0);
    c.net.add_link(2,1,8,0);
    c.net.add_link(1,0,1,0);
    check(run(c).decisions.empty(),"legacy hop limit");
    auto a=run(c,{true,false});
    check(a.decisions.size()==1 && a.decisions[0].extended && a.decisions[0].moved(),"relay");
    auto observed=schedule(c.dag,c.ps,c.net,c.costs(),{true,true},true);
    auto full=FullTcaHeftScheduler{}.schedule(c.dag,c.ps,c.net,c.costs());
    test::identical_commits(full,observed.plan);
    test::identical_trials(full,observed.plan);
    check(a.decisions[0].q0==end_time(c,observed) && a.decisions[0].q1==end_time(c,a),
          "multihop projection");
    auto v=c.dag.add_task(1,10);
    c.dag.add_dependency(3,v,0);
    check(run(c,{true,true}).decisions.at(0).extended,"internal receiver");
    auto multi=step51::boundary(step51::Boundary::ThirdRequest);
    check(run(multi,{true,true}).decisions.at(0).extended,"additional transfer");
}
static void peft_test() {
    auto c=step6::cluster(2,false);
    c.dag.add_task(2,2);
    c.dag.add_task(8,2);
    c.dag.add_dependency(0,1,1024);
    auto cost=c.costs();
    auto o=table(c.dag,c.ps,cost);
    check(o.oct[0][0]==5 && o.oct[0][1]==4 && o.rank[0]==4.5 && o.rank[1]==0,"OCT");
    auto p=peft(c.dag,c.ps,cost);
    check(p.execution_order[1]==std::vector<TaskId>({0,1}),"OEFT");
    auto z=c.dag.add_task(2,4);
    c.dag.add_dependency(1,z,0);
    check(!std::isfinite(table(c.dag,c.ps,cost).oct[z][0]),"forbidden processor");
}
static void legacy() {
    std::size_t tests=0, comparisons=0, harms=0, saved=0;
    auto verify=[&](const Case& c) {
        for (auto r:{PlacementRule::Joint,PlacementRule::XOnly,PlacementRule::JoinOnly}) {
            auto old=JointPlacementScheduler{}.schedule(c.dag,c.ps,c.net,c.costs(),r);
            auto now=run(c,{false,false,r});
            test::identical_commits(old.schedule,now.plan);
            test::identical_trials(old.schedule,now.plan);
            std::size_t k=0;
            for (auto& d:old.decisions) if (d.comparison) {
                auto& a=now.decisions.at(k++);
                check(a.x==d.task && a.s0==d.comparison->keep.score &&
                      a.s1==d.comparison->local.score,"legacy score");
            }
            check(k==now.decisions.size(),"legacy coverage");
        }
        ++tests;
    };
    step51::for_each_case(verify);
    check(tests==129,"old development matrix");
    for (unsigned s=0;s<10;++s) for (int p:{2,3}) for (bool h:{false,true}) for(bool y:{false,true}) {
        auto c=step6::probe(s,p,h,y);
        verify(c);
        auto base=schedule(c.dag,c.ps,c.net,c.costs(),{},true);
        comparisons+=base.decisions.size();
        if (end_time(c,run(c))>end_time(c,base)) {
            ++harms;
            saved+=end_time(c,run(c,{false,true}))==end_time(c,base);
        }
    }
    std::cout<<comparisons<<" comparisons, "<<harms<<" regressions, "<<saved<<" avoided\n";
    check(comparisons==61 && harms==4 && saved==4,"historical interventions");
}
int main(int argc,char** argv) try {
    std::string key=argc==2 ? argv[1] : "";
    if (key=="slots") slots();
    else if (key=="controls") controls();
    else if (key=="triggers") triggers();
    else if (key=="peft") peft_test();
    else if (key=="legacy") legacy();
    else return 2;
    return 0;
} catch(const std::exception& e) { std::cerr<<e.what()<<'\n'; return 1; }
