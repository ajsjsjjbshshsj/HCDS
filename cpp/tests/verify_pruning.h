#pragma once

#include "compare_schedules.h"
#include "hcds/sp_tca_heft_scheduler.h"

#include <algorithm>
#include <string>

namespace test {

inline std::size_t trial_count(const TcaHeftResult& plan) {
    std::size_t total = 0;
    for (const auto& row : plan.trials) total += row.size();
    return total;
}

// 按实际评价顺序，用 Full 的逐位置记录独立重建每一步的 U。
// 被剪位置没有自己的 EFT，必须逐项验证它在原 Full 中严格落败。
inline std::optional<double> verify_pruning(const TcaHeftResult& full, const SimulationResult& base,
                                            const hcds::SpTcaHeftResult& sp, const SimulationResult& sim) {
    using hcds::Screening;
    const auto& actual = sp.schedule;
    const auto& counts = sp.counts;
    identical_commits_and_replay(full, base, actual, sim);
    check(counts.feasible == trial_count(full) && counts.evaluated == trial_count(actual) &&
          sp.audit.size() == counts.feasible, "wrong candidate counts");
    std::size_t k = 0, lower = 0, capacity = 0, slot = 0, zero = 0, numeric = 0;
    std::optional<double> smallest_loss;
    for (const auto task : full.scheduling_order) {
        const auto& all = full.trials[task];
        const auto& kept = actual.trials[task];
        std::vector<bool> seen(all.size());
        std::optional<double> upper;
        std::pair<double, hcds::ProcessorId> previous{};
        std::size_t evaluations = 0;
        for (std::size_t j = 0; j < all.size(); ++j) {
            const auto& row = sp.audit.at(k++);
            auto locate = [&](const auto& trials) {
                return std::lower_bound(trials.begin(), trials.end(), row.processor,
                    [](const auto& t, auto id) { return t.processor_id < id; });
            };
            const auto ref = locate(all);
            const auto key = std::make_pair(row.lower_bound_s, row.processor);
            check(row.task == task && ref != all.end() && ref->processor_id == row.processor &&
                  !seen[ref - all.begin()] && (j == 0 || previous < key),
                  "missing/duplicate candidate or unexpected evaluation order");
            previous = key;
            seen[ref - all.begin()] = true;
            check(row.incumbent_s == upper && row.lower_bound_s <= ref->finish_time_s,
                  "invalid incumbent or non-admissible lower bound");
            const auto found = locate(kept);
            const bool tried = found != kept.end() && found->processor_id == row.processor;
            const bool basic = row.action == Screening::LowerBound;
            const bool window = row.action == Screening::Capacity || row.action == Screening::SlotDeadline;
            check(tried == !(basic || window) && row.proof.has_value() == window, "wrong skip label");
            if (tried) {
                check(trial_key(*ref) == trial_key(*found), "retained trial differs from Full");
                if (!upper || ref->finish_time_s < *upper) upper = ref->finish_time_s;
                ++evaluations;
                zero += row.action == Screening::ZeroFallback;
                numeric += row.action == Screening::NumericFallback;
            } else {
                if (!upper || ref->finish_time_s <= *upper) {
                    throw std::runtime_error("unsafe cut, task " + std::to_string(task) +
                                             " processor " + std::to_string(row.processor));
                }
                const double loss = ref->finish_time_s - *upper;
                if (!smallest_loss || loss < *smallest_loss) smallest_loss = loss;
                if (basic) {
                    check(row.lower_bound_s > *upper, "lower bound did not beat incumbent");
                } else {
                    check(row.proof->demand_lower_s > row.proof->available_upper_s &&
                          row.proof->window_end_s <= row.proof->latest_start_upper_s &&
                          row.proof->latest_start_upper_s <= *upper, "invalid capacity proof");
                }
                lower += basic;
                capacity += row.action == Screening::Capacity;
                slot += row.action == Screening::SlotDeadline;
            }
        }
        check(evaluations == kept.size() && upper == full.finish_times[task], "incomplete evaluation");
    }
    check(counts.by_lower_bound == lower && counts.by_capacity == capacity && counts.by_slot == slot &&
          counts.zero_fallback == zero && counts.numeric_fallback == numeric, "wrong breakdown");
    return smallest_loss;
}

}  // namespace test
