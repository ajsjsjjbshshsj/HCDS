#pragma once
#include "../order810/inputs.h"
namespace research811 {
using study89::Sample;
using study89::Case;

inline std::vector<Sample> matrix(const std::filesystem::path& root) {
    std::vector<Sample> rows;
    for (bool sync:{false,true}) for (unsigned i=0;i<(sync?32u:40u);++i) {
        const auto dag=research810::generate(1000+i,sync);
        unsigned seed=(sync?811200u:811100u)+i;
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
            auto sep=id.rfind('_');
            if (sep==std::string::npos) throw std::invalid_argument("unknown source");
            rows.push_back({std::move(x.c),"public",id.substr(0,sep),topo,id.substr(sep+1),0,target});
        }
    }
    if (rows.size()!=404) throw std::runtime_error("missing workflow sources");
    return rows;
}
} // namespace research811
