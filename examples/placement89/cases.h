#pragma once
#include "step6_cases.h"
#include "step86_cases.h"
#include <fstream>

namespace study89 {
using step45::Case;
struct Sample {
    Case c;
    std::string family, group, network, tail;
    unsigned seed;
    double target;
};

inline Case mechanism(unsigned i, const std::string& tail, bool relay) {
    Case c;
    c.net.add_node("a");
    c.net.add_node("b");
    if (relay) {
        c.net.add_node("relay");
        c.net.add_link(0,2,8./7,0);
        c.net.add_link(2,1,8,0);
    } else c.net.add_link(0,1,1,0);
    c.net.add_link(1,0,1,0);
    c.ps.add_processor(1,100,0);
    c.ps.add_processor(3,50,1);
    c.ps.add_processor(3,50,1);
    // Split one unit of local work into a chain with exact binary durations.
    auto a=c.dag.add_task(1-(12+i)/64.,100);
    for (unsigned k=0;k<12+i;++k) {
        auto v=c.dag.add_task(1./64,100);
        c.dag.add_dependency(a,v,0);
        a=v;
    }
    auto b=c.dag.add_task(1,100);
    auto r=c.dag.add_task(6,10);
    auto j=c.dag.add_task(12+3*(i%6),10);
    auto x=c.dag.add_task(9,10);
    c.dag.add_dependency(a,b,0);
    c.dag.add_dependency(a,x,3);
    c.dag.add_dependency(b,j,1);
    c.dag.add_dependency(r,j,2);
    if (tail!="none") c.dag.add_task(tail=="early" ? 7 : 2+0.75*(i/6), tail=="free" ? 10 : 100);
    return c;
}

// Independent sync waves. The width and round count identify each base graph.
inline void sync(Case& c, unsigned i, unsigned seed) {
    std::mt19937 rnd(seed);
    hcds::TaskId barrier=0;
    for (unsigned r=0;r<3+i/16;++r) {
        std::vector<hcds::TaskId> layer;
        double bytes=1024*(2+rnd()%7);
        for (unsigned k=0;k<5+i%16;++k) {
            auto v=c.dag.add_task(16*(1+rnd()%8),2);
            if (r) c.dag.add_dependency(barrier,v,bytes);
            layer.push_back(v);
        }
        barrier=c.dag.add_task(8*(1+rnd()%4),i%2 ? 8 : 2);
        for (auto v:layer) c.dag.add_dependency(v,barrier,bytes);
    }
}

inline void general(Case& c,unsigned seed) {
    step6::general(c,"layered",seed);
    // A sparse set of high-memory tasks, never adjacent across layers.
    auto graph=std::move(c.dag);
    c.dag={};
    for (auto& t:graph.tasks()) {
        bool pinned=(t.id/12)%2==1 && (t.id+seed)%5==0;
        c.dag.add_task(t.workload_mi,pinned ? 8 : t.memory_demand_mb);
    }
    for (auto& t:graph.tasks()) for (auto& e:graph.adjacency()[t.id])
        c.dag.add_dependency(t.id,e.to,e.data_size_bytes);
}

inline std::vector<Sample> matrix(const std::filesystem::path& root) {
    std::vector<Sample> rows;
    for (std::string f:{"general","sync"}) for (unsigned i=0;i<(f=="general"?40u:32u);++i) {
        unsigned seed=(f=="general" ? 890100 : 890200)+i;
        std::string group=f+"_"+std::to_string(seed);
        for (bool rack:{false,true}) for (int p:{4,8}) {
            auto c=step6::cluster(p,rack);
            if (f=="general") general(c,seed); else sync(c,i,seed);
            const double target=f=="general" ? (i%2 ? 1 : 5) : (i%4<2 ? 5 : 10);
            c=step6::scale(c,target/step6::measured_ccr(c));
            std::string net=rack?"rack":"direct";
            c.name=group+"_"+net+"_p"+std::to_string(p);
            rows.push_back({std::move(c),f,group,net,"na",seed,target});
        }
    }
    for (unsigned i=0;i<24;++i) for (bool relay:{false,true})
        for (std::string y:{"none","early","late","free"}) {
            auto c=mechanism(i,y,relay);
            std::string net=relay?"relay":"one";
            auto group="slot_"+std::to_string(i);
            c.name=group+"_"+net+"_"+y;
            rows.push_back({std::move(c),"slot",group,net,y,i,0});
        }
    std::ifstream ids(root/"index.txt");
    std::string id;
    while (ids>>id) {
        std::ifstream input(root/(id+".txt"));
        auto dag=step86::inputs::parse_public(input);
        for (std::string topo:{"direct","middle"}) for (double target:{0.,5.}) {
            step86::Input x;
            x.layout="blocked"; x.speed="mixed"; x.topology=topo;
            x.c.dag=dag;
            x.c.name=id+"_"+topo+(target>0 ? "_high":"_native");
            x.target=target;
            step86::inputs::configure(x,8);
            rows.push_back({std::move(x.c),"public",id,topo,"na",0,target});
        }
    }
    if (rows.size()!=540) throw std::runtime_error("missing sources");
    return rows;
}
} // namespace study89
