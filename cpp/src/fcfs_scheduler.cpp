#include "hcds/fcfs_scheduler.h"
#include "simulation_time.h"

#include <algorithm>
#include <cstddef>
#include <functional>
#include <optional>
#include <queue>
#include <stdexcept>
#include <utility>
#include <vector>

namespace hcds {
namespace {

// 在内存可行的处理器中选一台：
// 优先 ID 最小的已空闲者；没有空闲的，选最早空闲者（同刻选 ID 小的）。
std::optional<ProcessorId> find_feasible_processor(
    const Task& task,
    const ProcessorSet& processors,
    const std::vector<double>& processor_available_time,
    double eligible_time) {
    std::optional<ProcessorId> best;
    for (ProcessorId id = 0; id < processors.size(); ++id) {
        if (!processors.is_memory_feasible(id, task.memory_demand_mb)) {
            continue;  // 内存放不下，直接跳过
        }
        // 按 ID 升序扫描，首个已空闲的可行处理器一定胜出。
        if (processor_available_time[id] <= eligible_time) {
            return id;
        }
        if (!best || processor_available_time[id] < processor_available_time[*best]) {
            best = id;  // 同刻空闲时保留较小 ID。
        }
    }
    return best;
}

}  // namespace

SimulationPlan FcfsScheduler::schedule(const Dag& dag,
                                       const ProcessorSet& processors) const {
    const std::size_t n = dag.tasks().size();
    const std::size_t p = processors.size();

    // 入度：遍历邻接表，给每条边的目标任务计数
    std::vector<std::size_t> indegree(n, 0);
    for (TaskId from = 0; from < n; ++from) {
        for (const Edge& edge : dag.adjacency()[from]) {
            ++indegree[edge.to];
        }
    }

    std::vector<double> eligible_time(n, 0.0);
    std::vector<double> processor_available_time(p, 0.0);

    // 候选只需所有前驱已分配，运行时 Ready 还要求数据实际到达。
    using Candidate = std::pair<double, TaskId>;
    std::priority_queue<Candidate, std::vector<Candidate>, std::greater<Candidate>> candidates;
    for (TaskId task = 0; task < n; ++task) {
        if (indegree[task] == 0) {
            candidates.emplace(0.0, task);
        }
    }

    SimulationPlan plan;
    plan.processor_for_task.assign(n, 0);

    std::size_t scheduled = 0;
    while (!candidates.empty()) {
        const auto [eligible, task_id] = candidates.top();
        candidates.pop();
        const Task& task = dag.tasks()[task_id];

        const auto processor = find_feasible_processor(
            task, processors, processor_available_time, eligible);
        if (!processor.has_value()) {
            throw std::domain_error("no memory-feasible processor");
        }
        plan.processor_for_task[task_id] = *processor;

        // 预计时间只用于放置。实际启动还需等待模拟器交付全部输入。
        const double start =
            std::max(eligible, processor_available_time[*processor]);
        const double finish = detail::finish_time(start, processors.execution_time(task, *processor));
        processor_available_time[*processor] = finish;

        // 更新后继：eligible_time 取 max，入度归零才入堆
        for (const Edge& edge : dag.adjacency()[task_id]) {
            eligible_time[edge.to] = std::max(eligible_time[edge.to], finish);
            if (--indegree[edge.to] == 0) {
                candidates.emplace(eligible_time[edge.to], edge.to);
            }
        }
        ++scheduled;
    }

    if (scheduled != n) {
        throw std::runtime_error("dag contains a cycle");
    }
    return plan;
}

}  // namespace hcds
