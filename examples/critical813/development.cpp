#include "projection813.h"
#include "../diverse812/matrix812.h"
#include "../order810/records.h"

int main(int argc,char** argv) {
    using namespace hcds::look;
    if (argc!=2) return 1;
    records::Csv out(argv[1],"case,round,planned,projected,inversions,critical,slot_edges");
    for (auto& row:research812::matrix()) {
        auto& c=row.c;
        auto cost=c.costs();
        int k=0;
        for (auto model:{Model::None,Model::Queue}) for (auto order:{Order::Rank,Order::Topo,Order::Wave}) {
            auto r=make(c.dag,c.ps,c.net,cost,order,model);
            auto f=critical::project(c.dag,c.ps,c.net,r.schedule);
            out.row(c.name,k++,r.schedule.predicted_makespan,f.end,f.inversions,f.critical,f.slot_edges);
        }
        const auto t=adaptive::serial(c.dag,c.ps).time;
        out.row(c.name,k,t,t,0,0,0);
    }
    out.file.close();
}
