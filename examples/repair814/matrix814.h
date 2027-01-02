#pragma once
#include "../diverse812/matrix812.h"

namespace research814 {
using study89::Sample;
using study89::Case;
inline std::vector<Sample> matrix() {
    std::vector<Sample> rows;
    for (std::string f:{"general","sync","skew"}) {
        bool sync=f=="sync",stress=f=="skew";
        unsigned n=stress?24:(sync?32:40);
        for (unsigned i=0;i<n;++i) {
            unsigned seed=(stress?814300u:(sync?814200u:814100u))+i;
            auto dag=stress?research812::skew(seed):research810::generate(4000+i,sync);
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
} // namespace research814
