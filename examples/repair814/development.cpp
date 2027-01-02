#include "repair.h"
#include "../critical813/matrix813.h"
#include "../order810/records.h"

int main(int argc,char** argv) {
    using namespace hcds::look;
    if (argc!=2) return 1;
    records::Csv out(argv[1],"case,round,hops,first,once,twice,final,passes");
    for (auto& row:research813::matrix()) {
        auto& c=row.c;
        auto cost=c.costs();
        int k=0;
        for (auto model:{Model::None,Model::Queue}) for (auto order:{Order::Rank,Order::Topo,Order::Wave}) {
            auto r=make(c.dag,c.ps,c.net,cost,order,model);
            auto f=critical::project(c.dag,c.ps,c.net,r.schedule);
            repair::History steps;
            auto q=repair::predict(c.dag,c.ps,c.net,r.schedule,&steps);
            test::check(q.stable && f.end==steps.front().end &&
                              f.inversions==steps.front().drops,"initial projection mismatch");
            auto value=[&](std::size_t i){return steps[std::min(i,steps.size()-1)].end;};
            out.row(c.name,k++,q.hops,value(0),value(1),value(2),q.end,q.sweeps);
        }
    }
    out.file.close();
}
