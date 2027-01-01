#pragma once
#include "../adaptive811/adaptive.h"
#include <algorithm>
#include <tuple>

namespace hcds::look::seven {
// The simulator sorts same-time requests by dependency, then hop. A link
// calendar, however, may contain an advance reservation for a later request.
using Request=std::tuple<double,TaskId,TaskId,std::size_t,std::size_t>;
struct Service {
    double start,end;
    Request key;
};
inline double overtaking(std::vector<Service>& spans) {
    if (spans.size()<2) return 0;
    std::sort(spans.begin(),spans.end(),[](const Service& a,const Service& b) {
        return a.start>b.start;
    });
    auto earliest=spans.front().key;
    double moved=0;
    for (const auto& entry:spans) {
        if (earliest<entry.key) moved+=entry.end-entry.start;
        else earliest=entry.key;
    }
    return moved;
}

inline double disorder(const TcaHeftResult& s,std::size_t links) {
    std::vector<std::vector<Service>> rows(links);
    for (const auto& tr:s.reservations) {
        auto u=tr.source_task_id;
        double arrival=s.finish_times.at(u);
        std::size_t j=0;
        for (auto& h:tr.hops) {
            rows.at(h.link_id).push_back({h.start_time_s,h.finish_time_s,
                    {arrival,u,tr.destination_task_id,tr.dependency_order,j++}});
            arrival=h.finish_time_s;
        }
    }
    double worst=0;
    for (auto& row:rows) worst=std::max(worst,overtaking(row));
    return worst;
}
} // namespace hcds::look::seven
