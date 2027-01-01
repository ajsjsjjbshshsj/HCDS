#include "risk.h"
#include "../adaptive811/matrix.h"
#include "../order810/records.h"

int main(int argc,char** argv) {
    using namespace hcds::look;
    if (argc!=3) return 1;
    records::Csv out(argv[2],"case,round,planned,disorder");
    for (auto& row:research811::matrix(argv[1])) {
        auto& c=row.c;
        auto cost=c.costs();
        int k=0;
        for (auto model:{Model::None,Model::Queue}) for (auto order:{Order::Rank,Order::Topo,Order::Wave}) {
            auto r=make(c.dag,c.ps,c.net,cost,order,model);
            out.row(c.name,k++,r.schedule.predicted_makespan,seven::disorder(r.schedule,c.net.link_count()));
        }
        out.row(c.name,k,adaptive::serial(c.dag,c.ps).time,0);
    }
    out.file.close();
}
