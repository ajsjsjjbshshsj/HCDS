#pragma once
#include "cases.h"

namespace research810 {
using study89::Sample;
using study89::Case;
using hcds::TaskId;

// Different layer widths, fan-in, skip edges and barrier structure from 8.9.
// Separate generator advances from all argument evaluation orders.
inline hcds::Dag generate(unsigned i,bool sync) {
    std::mt19937 rng((sync ? 810200u:810100u)+i);
    hcds::Dag g;
    std::vector<TaskId> prev,older;
    for (unsigned r=0;r<(sync?4+i%3:6+i%4);++r) {
        std::vector<TaskId> layer;
        unsigned width=sync?6+rng()%13:8+rng()%7;
        double packet=1024*(2+rng()%7);
        for (unsigned j=0;j<width;++j) {
            bool pinned=!sync && r%3==1 && (j+i)%5==0;
            double mb=sync?2:(pinned?8:1u<<(rng()%3));
            auto v=g.add_task(16*(1+rng()%8),mb);
            layer.push_back(v);
            if (!r) continue;
            if (sync) {
                g.add_dependency(prev.at(0),v,packet);
            } else {
                auto sources=prev;
                auto degree=1+rng()%(i%2 ? 4:8);
                for (unsigned k=0;k<degree;++k) {
                    std::swap(sources[k],sources[k+rng()%(sources.size()-k)]);
                    g.add_dependency(sources[k],v,1024*(1+rng()%8));
                }
                if (!older.empty() && rng()%4==0) {
                    auto u=older[rng()%older.size()];
                    g.add_dependency(u,v,1024*(1+rng()%8));
                }
            }
        }
        if (sync) {
            if (i%2) {
                std::vector<TaskId> partial;
                for (unsigned j=0;j<width;j+=4) {
                    auto v=g.add_task(8*(1+rng()%4),2);
                    partial.push_back(v);
                    for (unsigned k=j;k<std::min(j+4,width);++k) g.add_dependency(layer[k],v,packet);
                }
                layer=std::move(partial);
            }
            auto join=g.add_task(8*(1+rng()%4),i%4>=2 ? 8:2);
            for (auto u:layer) g.add_dependency(u,join,packet);
            layer={join};
        }
        older=std::move(prev);
        prev=std::move(layer);
    }
    return g;
}

inline std::vector<Sample> matrix(const std::filesystem::path& root) {
    std::vector<Sample> rows;
    for (bool sync:{false,true}) for (unsigned i=0;i<(sync?40u:48u);++i) {
        const auto dag=generate(i,sync);
        unsigned seed=(sync?810200u:810100u)+i;
        std::string family=sync?"sync":"general";
        auto group=family+"_"+std::to_string(seed);
        double target=sync?(i%8<4?5:10):(i%8<4?1:5);
        for (bool rack:{false,true}) for (int p:{4,8}) {
            auto c=step6::cluster(p,rack);
            c.dag=dag;
            c=step6::scale(c,target/step6::measured_ccr(c));
            std::string net=rack?"rack":"direct";
            c.name=group+"_"+net+"_p"+std::to_string(p);
            rows.push_back({std::move(c),family,group,net,"na",seed,target});
        }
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
    if (rows.size()!=400) throw std::runtime_error("missing workflow sources");
    return rows;
}
} // namespace research810
