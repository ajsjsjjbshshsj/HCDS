#include "step83_audit.h"
#include "hcds/simulator.h"
#include "step52_cases.h"

#include <sstream>

namespace {
using namespace hcds;
using step45::Case;
using test::check;

struct Audit {
    Case c;
    std::string method;
    TcaHeftResult full;
    SpTcaHeftResult sp;
    SimulationResult base, sim;

    explicit Audit(Case input, std::string name = "both", bool cache = false)
        : c(std::move(input)), method(std::move(name)),
          full(FullTcaHeftScheduler{}.schedule(c.dag, c.ps, c.net, c.costs())),
          sp(FrontierScheduler{}.schedule(c.dag, c.ps, c.net, c.costs(), method == "pre" || method == "both",
                                         method == "stop" || method == "both", true, {true, cache})),
          base(Simulator{}.run(c.dag, c.ps, c.net, full.plan)),
          sim(Simulator{}.run(c.dag, c.ps, c.net, sp.schedule.plan)) {}

    std::string run() const {
        std::ostringstream out;
        step83::audit_positions(out, c, full, base, sp, sim, method);
        const std::string header = step83::position_header;
        const auto width = std::count(header.begin(), header.end(), ',');
        std::istringstream rows(out.str());
        std::string row;
        std::size_t n = 0;
        while (std::getline(rows, row)) {
            check(std::count(row.begin(), row.end(), ',') == width, "position schema mismatch");
            ++n;
        }
        check(n == c.dag.tasks().size() * c.ps.size(), "missing processor position");
        return out.str();
    }

    template<class Change>
    void reject(Change change) const {
        auto copy = *this;
        change(copy);
        test::rejects<std::runtime_error>([&] { copy.run(); }, "missed Step 8.3 mutation");
    }
};

// 添加不会改变所选路径的回程边，使所有处理器端点互相可达。
void connect(Case& c) {
    for (ProcessorId p = 0; p < c.ps.size(); ++p) c.net.add_link(p, (p + 1) % c.ps.size(), 1, 100);
}

// 四个生产者在 P0..3 同刻完成。P4 的四路输入在 10 s 到齐。
// P5 的共享跳在 2,7,7,7 s 收到请求，服务 2 s，最迟完成 13 s。
// 宽窗 [2,10) 的容量够用，但试排第三个输入结束于 11 s，已可判负。
Case staggered(bool tie = false, int extra_latency = 0) {
    Case c;
    c.name = tie ? "tie" : "partial";
    for (int i = 0; i < 6; ++i) {
        c.ps.add_processor(i < 4 ? 100 : (i == 4 && tie ? 2 : 5), i < 4 ? 1 : 2,
                           c.net.add_node("p" + std::to_string(i)));
    }
    const auto sw = c.net.add_node("shared");
    for (int i = 0; i < 4; ++i) {
        c.dag.add_task(100, 1);
        c.net.add_link(i, 4, 1, 8 + extra_latency);
        c.net.add_link(i, sw, 1, i ? 5 : 0);
    }
    c.net.add_link(sw, 5, 1, 1);
    connect(c);
    c.join = c.dag.add_task(10, 2);
    for (int i = 0; i < 4; ++i) c.dag.add_dependency(i, c.join, 1);
    return c;
}

void stop_and_pre() {
    for (const std::string method : {"basis", "pre", "stop", "both"}) {
        const Audit a(staggered(), method);
        const auto rows = a.run();
        const bool stop = method == "stop" || method == "both";
        check((rows.find(",pre,,") != std::string::npos) == (method == "pre" || method == "both"),
              "before-route ablation mismatch");
        check((rows.find(",stop,LC,") != std::string::npos) == stop, "early stop ablation mismatch");
        check(rows == Audit(staggered(), method, true).run(), "cache changed position evidence");
        if (stop) {
            const auto& last = a.sp.audit.back();
            check(last.processed_hops == 6 && last.partial_ready_s == 11 && last.partial_bound_s == 13 &&
                  last.incumbent_s == 12, "wrong staggered stop point");
        }
    }
    const Audit a(staggered());
    a.reject([](Audit& b) { b.sp.audit.front().certified = false; });
    a.reject([](Audit& b) { b.sp.audit.front().initial_s += 1; });
    a.reject([](Audit& b) { b.sp.audit.back().incumbent_s = 11; });
    a.reject([](Audit& b) { b.sp.audit.back().processed_hops = 5; });
    a.reject([](Audit& b) { b.sp.audit.back().processed_hops = 8; });
    a.reject([](Audit& b) { b.sp.audit.back().partial_ready_s += 1; });
    a.reject([](Audit& b) { b.sp.audit.back().partial_bound_s = 12; });
    a.reject([](Audit& b) { b.sp.audit.back().checks = 1; });
    a.reject([](Audit& b) { b.sp.counts.by_stop = 0; });
    a.reject([](Audit& b) { b.sp.schedule.trials[b.c.join].front().start_time_s += 1; });
    a.reject([](Audit& b) { b.sp.schedule.reservations.front().hops.front().finish_time_s += 1; });
    a.reject([](Audit& b) { b.sim.transfers.front().hops.front().request_round = 999u; });
    a.reject([](Audit& b) { b.method = "stop"; });
    a.reject([](Audit& b) { b.method = "pre"; });
    Audit(staggered(), "pre").reject([](Audit& b) { b.method = "both"; });

    // P4 路径延长 1 s，使 U=13。第六跳只能追平，最后一跳虽超出 U 也须计入完整试排。
    const Audit last(staggered(false, 1));
    last.run();
    const auto& row = last.sp.audit.back();
    check(row.incumbent_s == 13 && row.action == Screening::Evaluated &&
          last.sp.schedule.trials[last.c.join].size() == 2, "no work saved by stopping after the last hop");
}

void capacity_and_ties() {
    auto c = step52::probe(step52::Probe::Capacity);
    connect(c);
    const Audit capacity(c);
    check(capacity.run().find(",capacity,LC,") != std::string::npos, "missing capacity proof");
    capacity.reject([](Audit& b) { b.sp.audit.back().proof.value().demand_lower_s += 1; });

    // P5 先到，P4 后到。两者均在 15 s 结束，按处理器 ID 选 P4。
    const Audit tie(staggered(true));
    check(tie.run().find(",4,1,4,evaluated,LC,15,") != std::string::npos, "late tie did not win");
    tie.reject([](Audit& b) {
        b.full.plan.processor_for_task[b.c.join] = b.sp.schedule.plan.processor_for_task[b.c.join] = 5;
    });
    tie.reject([](Audit& b) {
        auto& rows = b.sp.audit;
        std::swap(rows.back(), rows[rows.size() - 2]);
        rows[rows.size() - 2].incumbent_s.reset();
        rows.back().incumbent_s = 15;
        std::swap(rows.back().checks, rows[rows.size() - 2].checks);
    });
}

void no_trial_and_fallback() {
    Case c;
    c.name = "isolation";
    c.ps.add_processor(1, 2, c.net.add_node("origin"));
    c.ps.add_processor(1, 1, c.net.add_node("isolated"));
    c.dag.add_task(1, 2);
    c.dag.add_task(1, 1);
    c.dag.add_dependency(0, 1, 1);
    const Audit isolated(c);
    const auto rows = isolated.run();
    check(rows.find("isolation,both,0,0,1,,0,memory,") != std::string::npos &&
          rows.find("isolation,both,1,1,1,,0,unreachable,") != std::string::npos &&
          isolated.sp.counts.unsafe == 2, "infeasible positions counted as cuts");
    isolated.reject([](Audit& b) { b.sp.audit.back().action = Screening::Evaluated; });

    Case adjacent;
    adjacent.name = "adjacent";
    adjacent.ps.add_processor(1, 1, adjacent.net.add_node("single"));
    adjacent.ps.add_processor(std::nextafter(1.0, 0.0), 1, 0);
    adjacent.dag.add_task(1, 1);
    adjacent.dag.add_task(0, 1);
    adjacent.dag.add_dependency(0, 1, 0);
    const auto trace = Audit(adjacent).run();
    check(trace.find(",numeric,L,") != std::string::npos && trace.find(",zero,,") != std::string::npos,
          "missing adjacent or zero fallback");
}
}  // namespace

int main() try {
    stop_and_pre();
    capacity_and_ties();
    no_trial_and_fallback();
    return 0;
} catch (const std::exception& e) {
    std::cerr << e.what() << '\n';
    return 1;
}
