#pragma once
#include "../diverse812/matrix812.h"

namespace research816 {
using study89::Sample;
using study89::Case;
// Stress the structural boundary with extra skip inputs into a barrier DAG.
// All new edges go from task zero to a later task with a different sole parent.
inline hcds::Dag mixed(unsigned i) {
    auto g=research810::generate(7000+i,true);
    std::vector<std::vector<hcds::TaskId>> parents(g.tasks().size());
    for (auto& t:g.tasks()) for (const auto& e:g.adjacency()[t.id]) parents[e.to].push_back(t.id);
    for (hcds::TaskId v=1;v<parents.size();++v)
        if (parents[v].size()==1 && parents[v][0]!=0 && (v*7+i)%10<2+i)
            g.add_dependency(0,v,4096);
    return g;
}

inline std::vector<Sample> matrix() {
    std::vector<Sample> rows;
    for (std::string f:{"general","sync","skew","mixed"}) {
        bool sync=f=="sync",stress=f=="skew";
        bool hybrid=f=="mixed";
        unsigned n=hybrid?8:stress?24:(sync?32:40);
        for (unsigned i=0;i<n;++i) {
            unsigned seed=(hybrid?816400u:stress?816300u:(sync?816200u:816100u))+i;
            auto dag=hybrid?mixed(i):stress?research812::skew(seed):research810::generate(6000+i,sync);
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
} // namespace research816
