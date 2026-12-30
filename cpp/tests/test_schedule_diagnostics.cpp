#include "hcds/schedule_diagnostics.h"
#include "hcds/simulator.h"
#include "step45_cases.h"
#include "test_support.h"

#include <algorithm>
#include <array>
#include <tuple>

namespace {
using namespace hcds;
using namespace test;
using step45::Case;

void same_transfers(const std::vector<TransferRecord>& a, const std::vector<TransferRecord>& b) {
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

void identical(const TcaHeftResult& a, const SimulationResult& s,
               const TcaHeftResult& b, const SimulationResult& t) {
    auto plan = [](const auto& r) {
        return std::tie(r.plan.processor_for_task, r.plan.execution_order, r.upward_ranks,
                        r.scheduling_order, r.data_ready_times, r.start_times, r.finish_times,
                        r.predicted_makespan);
    };
    auto trial = [](const auto& x) {
        return std::tie(x.processor_id, x.data_ready_time_s, x.start_time_s, x.finish_time_s);
    };
    auto totals = [](const auto& r) {
        return std::tie(r.makespan_s, r.total_computation_time_s,
                        r.total_communication_service_time_s, r.total_link_wait_time_s);
    };
    auto task = [](const auto& x) {
        return std::tie(x.task_id, x.processor_id, x.execution_time_s, x.state, x.ready_time_s,
                        x.start_time_s, x.finish_time_s);
    };
    check(plan(a) == plan(b) && a.trials.size() == b.trials.size(), "plan changed");
    check(totals(s) == totals(t) && s.tasks.size() == t.tasks.size(), "totals changed");
    for (TaskId i = 0; i < s.tasks.size(); ++i) {
        check(task(s.tasks[i]) == task(t.tasks[i]), "task changed");
        check(a.trials[i].size() == b.trials[i].size(), "trial count");
        for (std::size_t j = 0; j < a.trials[i].size(); ++j) {
            check(trial(a.trials[i][j]) == trial(b.trials[i][j]), "trial changed");
        }
    }
    same_transfers(a.reservations, b.reservations);
    same_transfers(s.transfers, t.transfers);
}

SimulationResult run(const Case& c, const SimulationPlan& plan) {
    return Simulator{}.run(c.dag, c.ps, c.net, plan);
}

struct Study {
    TcaHeftResult full;
    SimulationResult replay;
    ScheduleDiagnostics d;

    explicit Study(const Case& c) {
        const auto schedule = [&] {
            return FullTcaHeftScheduler{}.schedule(c.dag, c.ps, c.net, c.costs());
        };
        full = schedule();
        replay = run(c, full.plan);
        const auto before = full;
        const auto initial = replay;
        d = diagnose_full(c.dag, c.ps, c.net, full, replay);
        identical(before, initial, full, replay);
        const auto repeat = schedule();
        identical(before, initial, repeat, run(c, repeat.plan));
        check(full.plan.processor_for_task == c.fixed.processor_for_task &&
              full.plan.execution_order == c.fixed.execution_order, "Full departed from reference");
    }
};

void isolated_pairs() {
    for (int bytes = 1; bytes <= 4; ++bytes) {
        const auto c = step45::competition(false, bytes, 12);
        const Study s(c);
        const auto& ax = s.d.hops.at(0);
        check(s.full.predicted_makespan == 10 && ax.commit_index == 1 &&
              ax.replay.service_index == 0 && ax.planned->service_index == (bytes > 1 ? 1u : 0u) &&
              s.d.reversals.size() == (bytes > 1 ? 1u : 0u), "insertion is not reversal");
        const auto after = run(c, {{0, 0, 1, 1, 0}, {{0, 1, 4}, {2, 3}}});
        check(s.replay.tasks[3].start_time_s == 2 + bytes && s.replay.makespan_s == 9 + bytes &&
              after.tasks[3].start_time_s == 3 && after.makespan_s == 11, "two slots");
    }

    const std::array<int, 6> gains{-2, -1, 0, 1, 2, 2};
    for (int t = 4; t <= 9; ++t) {
        const auto c = step45::competition(true, 3, 3 * t);
        const Study s(c);
        check(s.full.scheduling_order == std::vector<TaskId>{2, 0, 1, 3, 4}, "placement order");
        const auto& x = s.full.trials.at(4);
        check(x.size() == 3 && x[0].finish_time_s == 11 && x[1].finish_time_s == 6 + t &&
              x[2].finish_time_s == 9, "unmodified Full X trials");
        const auto& d = s.d;
        const auto& ax = d.hops.at(0);
        const auto& bj = d.hops.at(1);
        check(d.reversals.size() == 1 && d.reversals[0].planned_first == 1 &&
              d.reversals[0].replay_first == 0 && bj.planned->start_s == 2 &&
              bj.planned->finish_s == 3 && ax.planned->start_s == 3 && ax.planned->finish_s == 6 &&
              ax.replay.start_s == 1 && ax.replay.finish_s == 4 &&
              bj.replay.start_s == 4 && bj.replay.finish_s == 5, "first reversal");
        const auto& e = d.inputs.at(2);
        check(e.source == 1 && e.destination == 3 && e.arrival_s == 5 && e.other_latest_s == 2 &&
              e.slot_release_s == 2 && e.wait_s == 2 && e.exposed_wait_s == 2 && e.on_finish_chain &&
              ax.on_finish_chain && bj.on_finish_chain && !d.tasks_on_finish_chain[4],
              "trace blocking transfer, not its consumer");
        const SimulationPlan move{{0, 0, 1, 1, 0}, {{0, 1, 4}, {2, 3}, {}}};
        const auto a = run(c, move);
        const auto ad = diagnose_replay(c.dag, c.ps, c.net, move, a);
        check(ad.hops.size() == 1 && !ad.hops[0].planned && a.total_link_wait_time_s == 0 &&
              s.replay.total_link_wait_time_s == 2 && s.replay.tasks[3].start_time_s == 5 &&
              a.tasks[3].start_time_s == 3 && s.replay.tasks[4].start_time_s == 4 &&
              s.replay.tasks[4].finish_time_s == 7 && a.tasks[4].start_time_s == 2 &&
              a.tasks[4].finish_time_s == 11, "move only X");
        check(s.replay.makespan_s == 5 + t && a.makespan_s == std::max(11, 3 + t) &&
              s.replay.makespan_s - a.makespan_s == gains[t - 4] &&
              ad.tasks_on_finish_chain[3] == (t >= 8) && ad.tasks_on_finish_chain[4] == (t <= 8),
              "plan tie at t=6 vs simultaneous exits at t=8");
    }
    for (int y : {1, 30}) {
        const auto c = step45::competition(true, 3, 24, y);
        const Study s(c);
        const auto a = run(c, {{0, 0, 1, 1, 0, 3}, {{0, 1, 4}, {2, 3}, {}, {5}}});
        check(s.d.inputs[2].exposed_wait_s == 2 && s.d.inputs[2].on_finish_chain == (y == 1) &&
              s.replay.makespan_s == std::max(13, y) && a.makespan_s == std::max(11, y),
              "independent exit can mask the saving");
    }
}

void two_hops() {
    for (bool shared : {true, false}) {
        std::array<int, 3> counts{};
        for (int t = 2; t <= 12; ++t) {
            for (int b = 1; b <= 5; ++b) {
                const auto c = step45::last_hop(shared, t, b);
                const Study s(c);
                const auto& h = s.d.hops.at(3);
                check(s.d.reversals.empty() && h.hop_index == 1 && h.replay.request_s == 2 &&
                      h.planned->request_s == 2 && h.replay.wait_s == (shared ? b : 0) &&
                      s.d.inputs[1].exposed_wait_s == h.replay.wait_s, "last hop");
                const auto m = run(c, {{0, 2, 2}, {{0}, {}, {1, 2}}}).makespan_s;
                const auto base = s.replay.makespan_s;
                check(base == 2 + (shared ? 2 : 1) * b + t && m == std::max(2 + b, t) + t,
                      "matched topology sweep");
                ++counts[base > m ? 0 : base == m ? 1 : 2];
            }
        }
        check(counts == (shared ? std::array<int, 3>{30, 5, 20} : std::array<int, 3>{0, 20, 35}),
              "improvements/ties/regressions");
    }
}

void slot_and_malformed_traces() {
    const auto c = step45::busy_slot();
    const Study s(c);
    const auto& d = s.d;
    const auto& b = d.inputs.at(1);
    const auto& cd = d.inputs.at(2);
    check(d.reversals.size() == 1 && d.reversals[0].link == 0 &&
          d.reversals[0].planned_first == 2 && d.reversals[0].replay_first == 1 &&
          d.hops[0].commit_index == 1 && d.hops[0].planned->service_index == 0 &&
          d.hops[0].request_index == 0, "C/B exchange after A insertion");
    check(b.arrival_s == 6 && b.slot_release_s == 16 && b.wait_s == 2 && b.exposed_wait_s == 0 &&
          !b.on_finish_chain && d.hops[1].on_finish_chain && cd.arrival_s == 8 &&
          cd.exposed_wait_s == 2 && cd.on_finish_chain, "masked join and link blocker");
    const auto ready = run(c, {s.full.plan.processor_for_task});
    check(s.full.predicted_makespan == 15 && s.replay.makespan_s == 17 &&
          ready.tasks[4].start_time_s == 6 && ready.makespan_s == 16, "15/17/16");
    auto invalid = [&](const auto& full, const auto& replay) {
        rejects<std::invalid_argument>([&] {
            diagnose_full(c.dag, c.ps, c.net, full, replay);
        }, "bad input accepted");
    };
    invalid(s.full, ready);
    auto changed = s.full;
    changed.reservations.pop_back();
    invalid(changed, s.replay);
    auto r = s.replay;
    r.transfers.push_back(r.transfers.front());
    invalid(s.full, r);
    r = s.replay;
    r.transfers[0].route_links[0] = r.transfers[0].hops[0].link_id = 1;
    invalid(s.full, r);
    r = s.replay;
    r.transfers[1].hops[0].finish_time_s += 1;
    invalid(s.full, r);
    r = s.replay;
    r.transfers[0].hops[0].request_round.reset();
    invalid(s.full, r);
    r = s.replay;
    r.transfers[0].data_size_bytes = 3;
    invalid(s.full, r);
    r = s.replay;
    std::reverse(r.transfers.begin(), r.transfers.end());
    check(diagnose_full(c.dag, c.ps, c.net, s.full, r).reversals.size() == 1,
          "alignment must not depend on replay vector order");
}

void simultaneous_rounds() {
    Case c;
    for (int w : {0, 1, 1, 1, 3, 1}) c.dag.add_task(w, 1);
    c.dag.add_dependency(2, 0, 0);
    for (TaskId u : {0, 1, 4}) c.dag.add_dependency(u, 3, 1);
    c.dag.add_dependency(5, 3, std::numeric_limits<double>::min());
    for (const auto* name : {"send", "receive", "fast"}) c.net.add_node(name);
    c.net.add_link(0, 1, 1, 0);
    c.net.add_link(2, 1, std::numeric_limits<double>::max(), 0);
    for (int node : {0, 0, 1, 1, 2}) c.ps.add_processor(1, 1, node);
    const SimulationPlan plan{{0, 1, 0, 2, 3, 4}, {{2, 0}, {1}, {3}, {4}, {5}}};
    const auto r = run(c, plan);
    const auto d = diagnose_replay(c.dag, c.ps, c.net, plan, r);
    const auto& a = d.hops.at(0);
    const auto& b = d.hops.at(1);
    const auto& z = d.hops.at(2);
    check(a.replay.request_s == 1 && b.replay.request_s == 1 && a.round > b.round &&
          b.request_index < a.request_index && a.replay.wait_s == 1, "round precedes ID");
    check(z.replay.finish_s == z.replay.start_s && !z.replay.service_index &&
          d.inputs.size() == 5 && d.hops.size() == 3 && d.reversals.empty(),
          "zero duration, zero bytes and shared endpoint");
    check(d.inputs[0].arrival_s == 3 && d.inputs[0].other_latest_s == 3 &&
          d.inputs[0].exposed_wait_s == 0 && d.inputs[0].on_finish_chain &&
          d.inputs[3].on_finish_chain && d.tasks_on_finish_chain[4], "tied last arrivals");
}

void direct_and_instant_full() {
    // 生产者偏好快机，消费者只能放慢机。逐项改变直达原因，避免混淆
    // 没有传输、传输有路径但无跳、以及真实的一跳服务耗时舍入为零。
    for (int mode = 0; mode < 3; ++mode) {
        const bool zero_bytes = mode == 0;
        const bool shared_endpoint = mode == 1;
        Case c;
        c.dag.add_task(10, 1);
        c.dag.add_task(1, 2);
        c.dag.add_dependency(0, 1, zero_bytes ? 0 : std::numeric_limits<double>::min());
        c.ps.add_processor(10, 1, 0);
        c.ps.add_processor(1, 2, shared_endpoint ? 0 : 1);
        c.net.add_node("producer");
        c.net.add_node("receiver");
        c.net.add_link(0, 1, std::numeric_limits<double>::max(), 0);
        c.fixed = {{0, 1}, {{0}, {1}}};
        const Study s(c);
        const auto& e = s.d.inputs.at(0);
        check(s.full.reservations.size() == (zero_bytes ? 0u : 1u) &&
              s.d.hops.size() == (mode == 2 ? 1u : 0u) && s.d.reversals.empty() &&
              e.planned_arrival_s == 1 && e.arrival_s == 1 && e.exposed_wait_s == 0 &&
              s.d.tasks_on_finish_chain[0], "direct and instantaneous Full delivery");
        if (mode == 2) {
            const auto& h = s.d.hops.at(0);
            check(!h.planned->service_index && !h.replay.service_index && h.on_finish_chain,
                  "instantaneous hop transmits dependency without occupying link");
        }
    }
}
}  // namespace

int main() try {
    isolated_pairs();
    two_hops();
    slot_and_malformed_traces();
    simultaneous_rounds();
    direct_and_instant_full();
    return 0;
} catch (const std::exception& e) {
    std::cerr << e.what() << '\n';
    return 1;
}
