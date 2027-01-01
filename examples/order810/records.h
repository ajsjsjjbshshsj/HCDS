#pragma once
// Keep 8.9's archived input and event formats without linking its CLI entry point.
#include "cases.h"
#include "step86_study.h"
#include "compare_schedules.h"
namespace research810 {
using namespace hcds;
using study89::Sample;
using test::check;
using records::Csv;
namespace fs=std::filesystem;
inline void catalog(const std::vector<Sample>& data,const fs::path& dir) {
    Csv design(dir/"design.csv","case,family,group,network,tail,seed,target,ccr,tasks,edges,processors");
    std::ofstream raw;
    raw.exceptions(std::ios::failbit|std::ios::badbit);
    raw.open(dir/"dag.txt",std::ios::binary);
    raw<<std::setprecision(17);
    for (auto& row:data) {
        auto& c=row.c;
        step86::serialize(raw,c);
        design.row(c.name,row.family,row.group,row.network,row.tail,row.seed,row.target,
                   step6::measured_ccr(c),c.dag.tasks().size(),step6::edge_count(c),c.ps.size());
    }
    raw.close();
    design.file.close();
}

inline void trace(std::ostream& out,const std::string& id,const SimulationResult& r,const SimulationPlan& plan) {
    out<<"case "<<id<<'\n';
    for (const auto& order:plan.execution_order) {
        out<<"slot";
        for (auto t:order) out<<' '<<t;
        out<<'\n';
    }
    for (const auto& t:r.tasks) {
        check(t.state==TaskState::Completed,"missing task");
        out<<"task "<<t.task_id<<' '<<t.processor_id<<' '<<t.ready_time_s<<' '<<t.start_time_s
           <<' '<<t.finish_time_s<<'\n';
    }
    std::size_t ix=0;
    for (const auto& f:r.transfers) {
        out<<"transfer "<<ix++<<' '<<f.source_task_id<<' '<<f.destination_task_id<<' '
           <<f.dependency_order<<' '<<f.data_size_bytes<<' '<<f.hops.size();
        for (auto v:f.route_nodes) out<<' '<<v;
        out<<'\n';
        std::size_t k=0;
        for (const auto& h:f.hops)
            out<<"hop "<<k++<<' '<<h.link_id<<' '<<h.start_time_s<<' '<<h.finish_time_s
               <<' '<<h.waiting_time_s<<' '<<h.request_round.value()<<'\n';
    }
}

} // namespace research810
