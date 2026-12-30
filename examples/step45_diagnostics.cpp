#include "step45_cases.h"

#include "hcds/heft_scheduler.h"
#include "hcds/link_reservation_table.h"
#include "hcds/schedule_diagnostics.h"
#include "hcds/simulator.h"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <utility>

namespace {
using namespace hcds;
using step45::Case;

// 输出固定格式，CTest 会在构建目录重新生成并逐文件核对。
struct Csv {
    std::ofstream file;
    Csv(const std::filesystem::path& path, const char* header) {
        file.exceptions(std::ios::failbit | std::ios::badbit);
        file.open(path, std::ios::binary);
        file << std::setprecision(std::numeric_limits<double>::max_digits10) << header << '\n';
    }

    template<class T> void field(const T& v) { file << ',' << v; }
    template<class T> void field(const std::optional<T>& v) {
        file << ',';
        if (v) file << *v;
    }
    template<class... Values> void row(const std::string& id, const Values&... fields) {
        file << id;
        (field(fields), ...);
        file << '\n';
    }
};

struct Report {
    Csv cases, tasks, hops, inputs, local;
    explicit Report(const std::filesystem::path& dir)
        : cases(dir / "cases.csv",
            "case_id,version,exits,structure,first_diff_task,reversal,join_delayed,heft_s,"
            "full_plan_s,full_replay_s,fixed_s,move_task,from,to,moved_s,delta_s,outcome"),
          tasks(dir / "tasks.csv",
            "case_id,variant,task,processor,slot,placement,plan_ready_s,plan_start_s,plan_finish_s,"
            "ready_s,start_s,finish_s,on_chain"),
          hops(dir / "hops.csv",
            "case_id,variant,source,destination,edge,hop,link,bytes,commit,plan_r,plan_s,plan_f,"
            "plan_wait,plan_position,r,round,request_index,s,f,wait,position,first_flip,on_chain"),
          inputs(dir / "inputs.csv",
            "case_id,variant,source,destination,edge,bytes,plan_arrival_s,arrival_s,wait_s,other_s,slot_s,"
            "start_s,exposed_s,on_chain"),
          local(dir / "calendar.csv",
            "case_id,bj_start_s,bj_finish_s,ax_start_s,ax_finish_s,j_finish_s,x_finish_s") {}

    void close() {
        for (auto* csv : {&cases, &tasks, &hops, &inputs, &local}) csv->file.close();
    }

    void trace(const Case& c, const std::string& variant, const SimulationPlan& plan,
               const SimulationResult& replay, const ScheduleDiagnostics& d,
               const TcaHeftResult* estimate = nullptr) {
        for (const auto& slot : plan.execution_order) {
            for (std::size_t i = 0; i < slot.size(); ++i) {
                const auto id = slot[i];
                const auto& t = replay.tasks.at(id);
                std::optional<std::size_t> placement;
                std::optional<double> ready, start, finish;
                if (estimate) {
                    const auto& order = estimate->scheduling_order;
                    placement = std::find(order.begin(), order.end(), id) - order.begin();
                    ready = estimate->data_ready_times[id];
                    start = estimate->start_times[id];
                    finish = estimate->finish_times[id];
                }
                tasks.row(c.name, variant, id, t.processor_id, i, placement, ready, start, finish,
                          t.ready_time_s, t.start_time_s, t.finish_time_s, d.tasks_on_finish_chain[id]);
            }
        }
        for (const auto& e : d.inputs) {
            inputs.row(c.name, variant, e.source, e.destination, e.dependency_order,
                       c.dag.adjacency()[e.source][e.dependency_order].data_size_bytes,
                       e.planned_arrival_s, e.arrival_s, e.wait_s, e.other_latest_s, e.slot_release_s,
                       replay.tasks[e.destination].start_time_s, e.exposed_wait_s, e.on_finish_chain);
        }
        std::vector<std::string> flip(d.hops.size());
        for (const auto& pair : d.reversals) {
            flip[pair.planned_first] = "plan_first";
            flip[pair.replay_first] = "replay_first";
        }
        for (std::size_t i = 0; i < d.hops.size(); ++i) {
            const auto& h = d.hops[i];
            const auto& p = h.planned;
            const auto& a = h.replay;
            hops.row(c.name, variant, h.source, h.destination, h.dependency_order, h.hop_index,
                     h.link, h.bytes, h.commit_index, p ? std::optional{p->request_s} : std::nullopt,
                     p ? std::optional{p->start_s} : std::nullopt,
                     p ? std::optional{p->finish_s} : std::nullopt,
                     p ? std::optional{p->wait_s} : std::nullopt, p ? p->service_index : std::nullopt,
                     a.request_s, h.round, h.request_index, a.start_s, a.finish_s, a.wait_s,
                     a.service_index, flip[i], h.on_finish_chain);
        }
    }
};

SimulationResult run(const Case& c, const SimulationPlan& plan) {
    return Simulator{}.run(c.dag, c.ps, c.net, plan);
}

bool same(const SimulationPlan& a, const SimulationPlan& b) {
    return a.processor_for_task == b.processor_for_task && a.execution_order == b.execution_order;
}

// 依放置顺序逐次比较已排任务在最终槽内的相对位置，后续插空不算早期分歧。
std::optional<TaskId> first_difference(const SimulationPlan& fixed, const TcaHeftResult& full) {
    std::vector<bool> placed(full.scheduling_order.size());
    for (auto id : full.scheduling_order) {
        placed[id] = true;
        const auto p = fixed.processor_for_task[id];
        if (full.plan.processor_for_task[id] != p) return id;
        auto prefix = [&](const SimulationPlan& plan) {
            std::vector<TaskId> result;
            for (auto t : plan.execution_order[p]) {
                if (placed[t]) result.push_back(t);
            }
            return result;
        };
        if (prefix(fixed) != prefix(full.plan)) return id;
    }
    return std::nullopt;
}

SimulationPlan relocate(SimulationPlan plan, TaskId id, ProcessorId to, TaskId join) {
    auto& old = plan.execution_order.at(plan.processor_for_task.at(id));
    const auto at = std::find(old.begin(), old.end(), id);
    if (at == old.end()) throw std::invalid_argument("task missing from source slot");
    old.erase(at);
    auto& slot = plan.execution_order.at(to);
    slot.insert(std::find(slot.begin(), slot.end(), join), id);
    plan.processor_for_task[id] = to;
    return plan;
}

void verify(const Case& c, bool ok, const char* message) {
    if (!ok) throw std::runtime_error(c.name + " " + message);
}

void record_pair(Report& report, const Case& c) {
    const auto full = FullTcaHeftScheduler{}.schedule(c.dag, c.ps, c.net, c.costs());
    const auto replay = run(c, full.plan);
    const auto d = diagnose_full(c.dag, c.ps, c.net, full, replay);
    report.trace(c, "full", full.plan, replay, d, &full);
    const auto diff = first_difference(c.fixed, full);
    const auto fixed = run(c, c.fixed);
    report.trace(c, "fixed", c.fixed, fixed, diagnose_replay(c.dag, c.ps, c.net, c.fixed, fixed));

    const auto exits = std::count_if(c.dag.adjacency().begin(), c.dag.adjacency().end(),
                                     [](const auto& edges) { return edges.empty(); });
    const bool delayed = replay.tasks[c.join].start_time_s > full.start_times[c.join];
    const bool flip = !d.reversals.empty();
    if (c.join == 4) {
        // 对映射模式只读取已经执行的槽序，绝不把该槽序传给这次模拟。
        const auto by_ready = run(c, {full.plan.processor_for_task});
        auto observed = full.plan;
        for (auto& slot : observed.execution_order) {
            std::sort(slot.begin(), slot.end(), [&](auto a, auto b) {
                return by_ready.tasks[a].start_time_s < by_ready.tasks[b].start_time_s;
            });
        }
        report.trace(c, "mapping_only", observed, by_ready,
                     diagnose_replay(c.dag, c.ps, c.net, observed, by_ready));
        const auto control = TopologyNoQueueScheduler{}.schedule(c.dag, c.ps, c.net, c.costs());
        const auto other = run(c, control.plan);
        report.trace(c, "no_queue", control.plan, other,
                     diagnose_replay(c.dag, c.ps, c.net, control.plan, other), &control);
        verify(c, same(observed, control.plan) && by_ready.makespan_s == 16 &&
                  other.makespan_s == 16, "dispatch controls");
        report.cases.row(c.name, "v1", exits, "three_senders", diff, flip, delayed, "",
                         full.predicted_makespan, replay.makespan_s, fixed.makespan_s,
                         "", "", "", "", "", "not_paired");
        return;
    }

    const auto heft = HeftScheduler{}.schedule(c.dag, c.ps, c.costs());
    const bool one_exit = exits == 1;
    const TaskId id = one_exit ? 1 : 4;
    const ProcessorId to = one_exit ? 2 : 0;
    const auto moved = relocate(c.fixed, id, to, c.join);
    const auto after = run(c, moved);
    report.trace(c, "moved", moved, after, diagnose_replay(c.dag, c.ps, c.net, moved, after));
    const double delta = fixed.makespan_s - after.makespan_s;
    const bool isolated = !one_exit && d.hops.size() == 2 &&
        d.hops[0].link == d.hops[1].link && !d.hops[0].hop_index && !d.hops[1].hop_index &&
        d.hops[0].destination == id && d.hops[1].destination == c.join &&
        d.hops[0].replay.finish_s > d.hops[0].replay.start_s &&
        d.hops[1].replay.finish_s > d.hops[1].replay.start_s;
    report.cases.row(c.name, "v1", exits, one_exit ? "one_exit" : isolated ? "isolated" : "other",
                     diff, flip, delayed, heft.predicted_makespan, full.predicted_makespan,
                     replay.makespan_s, fixed.makespan_s, id, c.fixed.processor_for_task[id],
                     to, after.makespan_s, delta, delta > 0 ? "better" : delta < 0 ? "worse" : "equal");

    if (!one_exit) {
        // 按固定前缀手工试排，和获选预约分开存档。
        LinkReservationTable calendar(1);
        const auto bj = calendar.reserve(0, 2, 1);
        const auto ax = calendar.reserve(0, 1, c.dag.adjacency()[0][1].data_size_bytes);
        const double j = bj.finish_time_s + c.dag.tasks()[3].workload_mi / 3;
        const double x = std::max(ax.finish_time_s, c.ps.size() == 2 ? j : 0.0) + 3;
        report.local.row(c.name, bj.start_time_s, bj.finish_time_s, ax.start_time_s,
                         ax.finish_time_s, j, x);
    }
    if (c.ps.size() < 4) verify(c, same(heft.plan, c.fixed), "HEFT mapping/slots");
}
}  // namespace

int main(int argc, char** argv) try {
    if (argc != 2) throw std::invalid_argument("usage: step45_diagnostics OUTPUT_DIR");
    std::filesystem::create_directories(argv[1]);
    Report report(argv[1]);
    for (int d = 1; d <= 4; ++d) record_pair(report, step45::competition(false, d, 12));
    for (bool shared : {true, false}) {
        for (int t = 2; t <= 12; ++t) {
            for (int b = 1; b <= 5; ++b) record_pair(report, step45::last_hop(shared, t, b));
        }
    }
    for (int w = 12; w <= 27; w += 3) record_pair(report, step45::competition(true, 3, w));
    for (int y : {1, 30}) record_pair(report, step45::competition(true, 3, 24, y));
    record_pair(report, step45::busy_slot());
    report.close();
    return 0;
} catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
}
