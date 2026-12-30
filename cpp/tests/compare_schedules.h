#pragma once

#include "hcds/tca_heft_scheduler.h"
#include "test_support.h"

#include <tuple>

namespace test {
using hcds::SimulationResult;
using hcds::TaskId;
using hcds::TcaHeftResult;
using hcds::TransferRecord;

inline void same_transfers(const std::vector<TransferRecord>& a, const std::vector<TransferRecord>& b) {
    check(a.size() == b.size(), "transfer count");
    auto key = [](const auto& t) {
        return std::tie(t.source_task_id, t.destination_task_id, t.dependency_order,
                        t.data_size_bytes, t.route_nodes, t.route_links);
    };
    auto hop = [](const auto& h) {
        return std::tie(h.link_id, h.start_time_s, h.finish_time_s, h.waiting_time_s, h.request_round);
    };
    for (std::size_t i = 0; i < a.size(); ++i) {
        check(key(a[i]) == key(b[i]) && a[i].hops.size() == b[i].hops.size(), "transfer changed");
        for (std::size_t j = 0; j < a[i].hops.size(); ++j) {
            check(hop(a[i].hops[j]) == hop(b[i].hops[j]), "hop changed");
        }
    }
}

// 轻量输出仍保留所有获选字段。候选明细的形状单独检查。
inline void identical_commits(const TcaHeftResult& a, const TcaHeftResult& b) {
    auto plan = [](const auto& r) {
        return std::tie(r.plan.processor_for_task, r.plan.execution_order, r.upward_ranks,
                        r.scheduling_order, r.data_ready_times, r.start_times, r.finish_times,
                        r.predicted_makespan);
    };
    check(plan(a) == plan(b), "plan changed");
    same_transfers(a.reservations, b.reservations);
}

inline void identical_replay(const SimulationResult& s, const SimulationResult& t) {
    auto totals = [](const auto& r) {
        return std::tie(r.makespan_s, r.total_computation_time_s,
                        r.total_communication_service_time_s, r.total_link_wait_time_s);
    };
    auto task = [](const auto& x) {
        return std::tie(x.task_id, x.processor_id, x.execution_time_s, x.state, x.ready_time_s,
                        x.start_time_s, x.finish_time_s);
    };
    check(totals(s) == totals(t) && s.tasks.size() == t.tasks.size(), "totals changed");
    for (TaskId i = 0; i < s.tasks.size(); ++i) {
        check(task(s.tasks[i]) == task(t.tasks[i]), "task changed");
    }
    same_transfers(s.transfers, t.transfers);
}

inline void identical_commits_and_replay(const TcaHeftResult& a, const SimulationResult& s,
                                         const TcaHeftResult& b, const SimulationResult& t) {
    identical_commits(a, b);
    check(a.trials.size() == b.trials.size(), "trial shape changed");
    identical_replay(s, t);
}

inline auto trial_key(const hcds::ProcessorTrial& x) {
    return std::tie(x.processor_id, x.data_ready_time_s, x.start_time_s, x.finish_time_s);
}

inline void identical_trials(const TcaHeftResult& a, const TcaHeftResult& b) {
    check(a.trials.size() == b.trials.size(), "trial shape changed");
    for (TaskId i = 0; i < a.trials.size(); ++i) {
        check(a.trials[i].size() == b.trials[i].size(), "trial count");
        for (std::size_t j = 0; j < a.trials[i].size(); ++j) {
            check(trial_key(a.trials[i][j]) == trial_key(b.trials[i][j]), "trial changed");
        }
    }
}

inline void identical(const TcaHeftResult& a, const SimulationResult& s,
                      const TcaHeftResult& b, const SimulationResult& t) {
    identical_commits_and_replay(a, s, b, t);
    check(a.trials.size() == s.tasks.size(), "missing trials");
    identical_trials(a, b);
}

}  // namespace test
