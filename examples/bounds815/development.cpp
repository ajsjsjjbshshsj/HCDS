#include "bounds.h"
#include "../repair814/matrix814.h"
#include "../order810/records.h"

int main(int argc,char** argv) {
    using namespace hcds::look;
    using namespace adaptive;
    if (argc!=2) return 1;
    records::Csv out(argv[1],"case,variant,round,winner,stop,tasks,trials,probes,sweeps,checks,watermark,lower,incumbent");
    for (auto& row:research814::matrix()) {
        auto& c=row.c;
        auto cost=c.costs();
        std::array<Plan,6> ref;
        for (int k=0;k<6;++k)
            ref[k]=make(c.dag,c.ps,c.net,cost,std::array<Order,3>{Order::Rank,Order::Topo,Order::Wave}[k%3],
                        k<3?Model::None:Model::Queue);
        for (int j:{0,2,4,7,8}) {
            bounds::Proofs e{};
            auto a=bounds::schedule(c.dag,c.ps,c.net,cost,bounds::options(j),&ref,&e);
            for (int k=0;k<6;++k) {
                auto& r=a.rounds[k];
                out.row(c.name,j,k,a.winner,r.stop,r.tasks,r.trials,r.probes,e[k].sweeps,e[k].checks,
                        e[k].watermark,e[k].lower,r.incumbent);
            }
        }
    }
    out.file.close();
}
