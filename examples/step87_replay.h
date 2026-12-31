#pragma once

#include "hcds/tca_heft_scheduler.h"

#include <cmath>
#include <iomanip>
#include <limits>
#include <locale>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace step87 {

// 只在明细审计时调用。规划预约与重放传输保留各自的顺序，不用向量下标跨阶段关联。
inline void replay(std::ostream& out, const std::string& case_id,
                   const hcds::TcaHeftResult& full, const hcds::SimulationResult& sim) {
    auto require = [](bool ok, const char* message) {
        if (!ok) throw std::invalid_argument(message);
    };
    auto value = [&](double x) {
        require(std::isfinite(x) && x >= 0, "invalid replay value");
        return x;
    };
    require(!case_id.empty() && case_id.find_first_not_of(
        "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_-.") == std::string::npos,
        "invalid replay case id");
    const auto& mapping = full.plan.processor_for_task;
    const auto& slots = full.plan.execution_order;
    const auto n = mapping.size();
    require(full.scheduling_order.size() == n && full.upward_ranks.size() == n &&
            full.trials.size() == n && full.data_ready_times.size() == n &&
            full.start_times.size() == n && full.finish_times.size() == n &&
            sim.tasks.size() == n && full.reservations.size() == sim.transfers.size(),
            "incomplete Full or replay");

    // 先完成一整例的校验，再写入归档。独立流隔离调用者的精度、进制和区域设置。
    std::ostringstream block;
    block.exceptions(std::ios::failbit | std::ios::badbit);
    block.imbue(std::locale::classic());
    block << std::setprecision(std::numeric_limits<double>::max_digits10)
          << "case " << case_id << '\n'
          << "size " << n << ' ' << slots.size() << ' ' << full.completed_trials << ' '
          << full.reservations.size() << ' ' << sim.transfers.size() << '\n';
    std::vector<bool> pending(n);
    std::size_t total = 0;
    for (const auto i : full.scheduling_order) {
        require(i < n && !pending[i] && mapping[i] < slots.size(), "invalid Full task order");
        pending[i] = true;
        block << "plan " << i << ' ' << mapping[i] << ' ' << value(full.upward_ranks[i]) << ' '
              << value(full.data_ready_times[i]) << ' ' << value(full.start_times[i]) << ' '
              << value(full.finish_times[i]) << '\n';
        bool winner = false;
        for (const auto& t : full.trials[i]) {
            block << "trial " << i << ' ' << t.processor_id << ' ' << value(t.data_ready_time_s)
                  << ' ' << value(t.start_time_s) << ' ' << value(t.finish_time_s) << '\n';
            winner |= t.processor_id == mapping[i] && t.data_ready_time_s == full.data_ready_times[i]
                      && t.start_time_s == full.start_times[i] && t.finish_time_s == full.finish_times[i];
            ++total;
        }
        require(winner, "missing Full winner");
    }
    require(total == full.completed_trials, "incomplete Full trials");
    std::size_t assigned = 0;
    for (std::size_t p = 0; p < slots.size(); ++p) {
        block << "slot " << p << ' ' << slots[p].size();
        for (const auto task : slots[p]) {
            require(task < n && pending[task] && mapping[task] == p, "invalid Full slot");
            pending[task] = false;
            ++assigned;
            block << ' ' << task;
        }
        block << '\n';
    }
    require(assigned == n, "incomplete Full slots");
    block << "predicted " << value(full.predicted_makespan) << '\n';

    auto transfers = [&](const std::vector<hcds::TransferRecord>& records, bool actual) {
        std::size_t index = 0;
        for (const auto& t : records) {
            require(t.route_nodes.size() == t.hops.size() + 1 && t.route_links.size() == t.hops.size(),
                    "incomplete transfer path");
            block << (actual ? "transfer " : "reserve ") << index++ << ' ' << t.source_task_id
                  << ' ' << t.destination_task_id << ' ' << t.dependency_order << ' '
                  << value(t.data_size_bytes) << ' ' << t.hops.size();
            for (const auto node : t.route_nodes) block << ' ' << node;
            block << '\n';
            for (std::size_t j = 0; j < t.hops.size(); ++j) {
                const auto& h = t.hops[j];
                require(t.route_links[j] == h.link_id && h.request_round.has_value() == actual,
                        "inconsistent link or request round");
                block << "hop " << j << ' ' << h.link_id << ' ' << value(h.start_time_s) << ' '
                      << value(h.finish_time_s) << ' ' << value(h.waiting_time_s) << ' ';
                if (actual) block << *h.request_round;
                else block << '-';
                block << '\n';
            }
        }
    };
    transfers(full.reservations, false);
    for (std::size_t i = 0; i < n; ++i) {
        const auto& t = sim.tasks[i];
        require(t.state == hcds::TaskState::Completed && t.task_id == i && t.processor_id == mapping[i],
                "incomplete replay task or different mapping");
        block << "task " << i << ' ' << t.processor_id << ' ' << value(t.execution_time_s)
              << " completed " << value(t.ready_time_s) << ' ' << value(t.start_time_s) << ' '
              << value(t.finish_time_s) << '\n';
    }
    transfers(sim.transfers, true);
    block << "totals " << value(sim.total_computation_time_s) << ' '
          << value(sim.total_communication_service_time_s) << ' ' << value(sim.total_link_wait_time_s)
          << "\nend " << value(sim.makespan_s) << '\n';
    const auto bytes = block.str();
    if (!out.write(bytes.data(), static_cast<std::streamsize>(bytes.size())))
        throw std::ios_base::failure("cannot write replay block");
}

}  // namespace step87
