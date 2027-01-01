#pragma once
#include "../order810/inputs.h"

namespace research812 {
using study89::Sample;
using study89::Case;

// Wide, unequal producers share a small set of reduction tasks. An optional second
// input and skewed payloads create both overtaking and masking opportunities.
inline hcds::Dag skew(unsigned seed) {
    std::mt19937 rng(seed);
    hcds::Dag g;
    std::vector<hcds::TaskId> previous;
    for (int layer=0;layer<4;++layer) {
        std::vector<hcds::TaskId> senders;
        const auto width=8+rng()%10;
        for (unsigned i=0;i<width;++i) {
            double work=(i%5==0?128:8)*(1+rng()%4);
            auto t=g.add_task(work,(i+layer)%6==0?4:2);
            if (layer) {
                const auto j=rng()%previous.size();
                g.add_dependency(previous[j],t,1024*(1+rng()%4));
                if (rng()%3==0) g.add_dependency(previous[(j+1)%previous.size()],t,4096);
            }
            senders.push_back(t);
        }
        previous.clear();
        for (unsigned i=0;i<3;++i) {
            auto v=g.add_task(8*(1+rng()%4),i==0?8:2);
            for (unsigned j=0;j<width;++j) if (i==0 || (j+i)%2==0) {
                const auto base=rng()%6==0?16384:512;
                double bytes=base*(1+rng()%3);
                g.add_dependency(senders[j],v,bytes);
            }
            previous.push_back(v);
        }
    }
    return g;
}

inline std::vector<Sample> matrix() {
    std::vector<Sample> rows;
    for (std::string f:{"general","sync","skew"}) {
        bool sync=f=="sync",stress=f=="skew";
        unsigned n=stress?24:(sync?32:40);
        for (unsigned i=0;i<n;++i) {
            unsigned seed=(stress?812300u:(sync?812200u:812100u))+i;
            auto dag=stress?skew(seed):research810::generate(2000+i,sync);
            auto group=f+"_"+std::to_string(seed);
            double target=f=="general"?(i%8<4?1:5):(i%8<4?5:10);
            for (bool rack:{false,true}) for (int p:{4,8}) {
                auto c=step6::cluster(p,rack);
                c.dag=dag;
                c=step6::scale(c,target/step6::measured_ccr(c));
                std::string net=rack?"rack":"direct";
                c.name=group+"_"+net+"_p"+std::to_string(p);
                rows.push_back({std::move(c),f,group,net,"na",seed,target});
            }
        }
    }
    return rows;
}
} // namespace research812
