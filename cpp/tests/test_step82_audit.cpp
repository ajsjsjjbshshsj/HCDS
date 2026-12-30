#include "step82_audit.h"
#include "hcds/simulator.h"
#include "step52_cases.h"

#include <sstream>

namespace {
using namespace hcds;
using test::check;
using step45::Case;
using step52::Probe;

struct Audit {
    Case c;
    TcaHeftResult full;
    SpTcaHeftResult sp;
    SimulationResult base, sim;

    explicit Audit(Case input, PruningLevel level = PruningLevel::SlotDeadline)
        : c(std::move(input)),
          full(FullTcaHeftScheduler{}.schedule(c.dag, c.ps, c.net, c.costs())),
          sp(SpTcaHeftScheduler{}.schedule(c.dag, c.ps, c.net, c.costs(), level, true)),
          base(Simulator{}.run(c.dag, c.ps, c.net, full.plan)),
          sim(Simulator{}.run(c.dag, c.ps, c.net, sp.schedule.plan)) {}

    std::string run(const std::string& method = "slot") const {
        std::ostringstream out;
        step82::audit_positions(out, c, full, base, sp, sim, method);
        std::istringstream rows(out.str());
        std::string row;
        const std::string header = step82::position_header;
        const auto width = std::count(header.begin(), header.end(), ',');
        std::size_t n = 0;
        while (std::getline(rows, row)) {
            check(std::count(row.begin(), row.end(), ',') == width, "position schema mismatch");
            ++n;
        }
        check(n == c.dag.tasks().size() * c.ps.size(), "must cover all task/processor pairs");
        return out.str();
    }
};

void reject_mutations() {
    const Audit reference(step52::probe(Probe::Gap));
    check(reference.run().find(",slot,LCST,") != std::string::npos, "missing tight proof");
    auto reject = [&](auto mutate) {
        auto copy = reference;
        mutate(copy);
        test::rejects<std::runtime_error>([&] { copy.run(); }, "missed changed audit");
    };
    reject([](Audit& a) { a.sp.audit.back().incumbent_s = 0; });
    reject([](Audit& a) { a.sp.audit.back().checks = 2; });
    reject([](Audit& a) { a.sp.audit.back().proof.value().demand_lower_s += 1; });
    reject([](Audit& a) { a.sp.schedule.reservations.front().hops.front().finish_time_s += 1; });
    reject([](Audit& a) { a.sim.transfers.front().hops.front().request_round = 999u; });

    // Smaller processor ID wins an EFT tie even when visited last.
    Audit tie(step52::probe(Probe::Tie));
    const auto task = tie.c.join;
    check(tie.run().find(",4,1,4,evaluated,") != std::string::npos, "late tie must win");
    auto wrong = tie;
    wrong.full.plan.processor_for_task[task] = wrong.sp.schedule.plan.processor_for_task[task] = 5;
    test::rejects<std::runtime_error>([&] { wrong.run(); }, "missed common winner error");
    auto& last = tie.sp.audit.back();
    check(last.processor == 4 && last.task == task && last.incumbent_s == 10, "expected tied trial");
    last.action = Screening::LowerBound;
    tie.sp.schedule.trials[task].erase(tie.sp.schedule.trials[task].begin());
    ++tie.sp.counts.by_lower_bound;
    --tie.sp.counts.evaluated;
    test::rejects<std::runtime_error>([&] { tie.run(); }, "must reject pruning a tie");
}

void no_trial_and_fallback() {
    Case c;
    c.name = "isolation";
    c.ps.add_processor(1, 2, c.net.add_node("origin"));
    c.ps.add_processor(1, 1, c.net.add_node("isolated"));
    c.dag.add_task(1, 2);
    c.dag.add_task(1, 1);
    c.dag.add_dependency(0, 1, 1);
    const auto rows = Audit(c).run();
    check(rows.find("isolation,slot,0,0,1,,0,memory,") != std::string::npos &&
          rows.find("isolation,slot,1,1,1,,0,unreachable,") != std::string::npos,
          "rejections must not be counted as cuts");
    Case adjacent;
    adjacent.ps.add_processor(1, 1, adjacent.net.add_node("single"));
    adjacent.ps.add_processor(std::nextafter(1.0, 0.0), 1, 0);
    adjacent.dag.add_task(1, 1);
    adjacent.dag.add_task(0, 1);
    adjacent.dag.add_dependency(0, 1, 0);
    const auto trace = Audit(adjacent).run();
    check(trace.find(",numeric,L,") != std::string::npos && trace.find(",zero,,") != std::string::npos,
          "missing adjacent or zero fallback");
}

void classify_work() {
    const auto multi = step52::probe(Probe::MultiHop);
    Audit(multi, PruningLevel::Ordered).run("ordered");
    Audit(multi, PruningLevel::NoQueue).run("lower");
    const auto rows = Audit(multi, PruningLevel::Capacity).run("capacity");
    check(rows.find(",capacity,LC,") != std::string::npos &&
          rows.find(",3,3,9,2,single,0,") != std::string::npos, "same-suffix shared links");

    // A previous transfer commits both links before the two unequal messages
    // to the final join. Neither trial can treat tentative reservations as old.
    Case c;
    c.name = "suffix";
    c.ps.add_processor(1, 2, c.net.add_node("origin"));
    c.ps.add_processor(10, 1, c.net.add_node("destination"));
    c.net.add_node("bridge");
    c.net.add_link(0, 2, 1, 0);
    c.net.add_link(2, 1, 1, 0);
    c.dag.add_task(1, 2);
    c.dag.add_task(1, 2);
    c.dag.add_task(20, 1);
    c.dag.add_task(10, 1);
    c.dag.add_dependency(0, 2, 1);
    c.dag.add_dependency(0, 3, 1);
    c.dag.add_dependency(1, 3, 2);
    c.dag.add_dependency(2, 3, 0);
    check(Audit(c).run().find(",3,2,4,2,multiple,1,") != std::string::npos,
          "mixed-suffix links with upstream prefix reservation");
}
}  // namespace

int main() try {
    reject_mutations();
    no_trial_and_fallback();
    classify_work();
    return 0;
} catch (const std::exception& e) {
    std::cerr << e.what() << '\n';
    return 1;
}
