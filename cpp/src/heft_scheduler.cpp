#include "hcds/dag.h"
#include <cstddef>
#include <vector>
#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <string>
#include <hcds/scheduling_cost.h>
#include "hcds/interval_calendar.h"
#include "hcds/processor_set.h"
#include "hcds/heft_scheduler.h"
#include "hcds/task_rank.h"
#include <optional>
namespace hcds {
namespace {

struct Predecessor {
    TaskId from;
    double data_size_bytes;
};

struct Placement{
    ProcessorId processor;
    double start_time;
    double finish_time;
};

using PredecessorList =
    std::vector<std::vector<Predecessor>>;

PredecessorList build_predecessors(const Dag& dag) {

    // 你的实现
    const std::size_t n=dag.tasks().size();
    PredecessorList predecessors(n);
    for(TaskId from=0;from<n;++from)
    {
      for(const auto& edge:dag.adjacency()[from])
      {
        predecessors[edge.to].push_back({from,edge.data_size_bytes});
      }
    }
    return predecessors;

}

double compute_ready_time(
  TaskId task_id,
  ProcessorId candidate,
  const PredecessorList& predecessors,
  const std::vector<ProcessorId>& processor_for_task,
  const std::vector<double>& finish_times,
  const StaticCommunicationCosts& communication) {

  double ready_time = 0.0;

  for (const auto& pred : predecessors[task_id]) {

      const ProcessorId from_processor =
          processor_for_task[pred.from];

      const double cost = communication.cost(
          from_processor,
          candidate,
          pred.data_size_bytes);

      const double arrival_time =
          finish_times[pred.from] + cost;

      if (!std::isfinite(arrival_time)) {
          throw std::overflow_error(
              "data arrival time overflow");
      }

      ready_time = std::max(ready_time, arrival_time);
  }

  return ready_time;
}

Placement select_processor(
    const Task& task,
    const ProcessorSet& processors,
    const PredecessorList& predecessors,
    const std::vector<ProcessorId>& processor_for_task,
    const std::vector<double>& finish_times,
    const StaticCommunicationCosts& communication,
    const std::vector<IntervalCalendar>& calendars) {

    std::optional<Placement> best;

    for (ProcessorId id = 0; id < processors.size(); ++id) {
        if (!processors.is_memory_feasible(id, task.memory_demand_mb)) {
            continue;
        }

        const double ready = compute_ready_time(
            task.id, id, predecessors, processor_for_task,
            finish_times, communication);
        const double duration = processors.execution_time(task, id);
        const auto [est, eft] = calendars[id].find_earliest(ready, duration);

        // 尚未找到可行方案时直接记下；否则只接受严格更小的 EFT。
        // 按 ID 升序扫描时，EFT 相同会保留较小的处理器 ID。
        if (!best || eft < best->finish_time) {
            best = Placement{id, est, eft};
        }
    }

    if (!best) {
        throw std::domain_error(
            "no memory-feasible processor for task " +
            std::to_string(task.id));
    }

    return *best;
}

}  // namespace

HeftResult HeftScheduler::schedule(
    const Dag& dag,
    const ProcessorSet& processors,
    const StaticCommunicationCosts& communication) const {

    HeftResult result;
    const std::size_t n = dag.tasks().size();

    // 1. 计算 upward rank
    result.upward_ranks = compute_upward_ranks(dag, processors, communication);

    // 2. 获取任务调度顺序
    result.scheduling_order = order_by_upward_ranks(dag, result.upward_ranks);

    // 3. 构建逆邻接表
    const PredecessorList predecessors = build_predecessors(dag);

    // 4. 初始化处理器日历
    std::vector<IntervalCalendar> calendars(processors.size());

    // 5. 初始化结果数组
    result.plan.processor_for_task.assign(n, 0);
    result.plan.execution_order.resize(processors.size());
    result.start_times.assign(n, 0.0);
    result.finish_times.assign(n, 0.0);

    // 6. 按调度顺序遍历任务
    for (const TaskId task_id : result.scheduling_order) {
        const Task& task = dag.tasks()[task_id];
        const Placement placement = select_processor(
            task, processors, predecessors, result.plan.processor_for_task,
            result.finish_times, communication, calendars);

        // 正式插入预约
        calendars[placement.processor].insert(
            placement.start_time, placement.finish_time);
        // 更新处理器映射
        result.plan.processor_for_task[task_id] = placement.processor;
        result.plan.execution_order[placement.processor].push_back(task_id);
        // 更新开始时间和完成时间
        result.start_times[task_id] = placement.start_time;
        result.finish_times[task_id] = placement.finish_time;
        // 更新 predicted_makespan
        result.predicted_makespan =
            std::max(result.predicted_makespan, placement.finish_time);
    }

    // 放置时允许插空，所以要按最终的计划起点恢复每台机器的执行顺序。
    // 同一时刻的零工作量任务保留放置时的拓扑先后，再启动正时长任务。
    for (auto& order : result.plan.execution_order) {
        std::stable_sort(order.begin(), order.end(), [&](TaskId a, TaskId b) {
            if (result.start_times[a] != result.start_times[b]) {
                return result.start_times[a] < result.start_times[b];
            }
            return result.finish_times[a] < result.finish_times[b];
        });
    }
    return result;
}

}  // namespace hcds
