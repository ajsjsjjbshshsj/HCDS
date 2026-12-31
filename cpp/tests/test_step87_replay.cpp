#include "step45_cases.h"
#include "step87_replay.h"
#include "test_support.h"
#include "hcds/simulator.h"

namespace {
using namespace hcds;
using test::check;
using test::rejects;

void hand_checked_timeline() {
    const auto c = step45::busy_slot();
    auto full = FullTcaHeftScheduler{}.schedule(c.dag, c.ps, c.net, c.costs());
    auto sim = Simulator{}.run(c.dag, c.ps, c.net, full.plan);
    std::ostringstream out;
    out << std::hex << std::scientific << std::setprecision(2);
    const auto flags = out.flags();
    step87::replay(out, c.name, full, sim);
    const auto text = out.str();
    check(out.flags() == flags && out.precision() == 2, "caller formatting changed");
    check(text.find("case slot_15_17_16\nsize 5 4 14 3 3\n") == 0, "wrong block size");
    for (const auto* expected : {
             "\ntrial 4 3 8 14 15\n", "\nslot 3 2 3 4\npredicted 15\n",
             "\nreserve 0 2 3 0 2 1 0 1\nhop 0 0 4 6 0 -\n",
             "\ntask 4 3 1 completed 6 16 17\n",
             "\ntransfer 2 2 3 0 2 1 0 1\nhop 0 0 6 8 2 0\n",
             "\ntotals 17 6 4\nend 17\n"}) {
        check(text.find(expected) != std::string::npos, expected);
    }
    step87::replay(out, c.name, full, sim);
    check(out.str() == text + text, "nondeterministic or missing block delimiter");

    std::ostringstream rejected;
    auto invalid = [&] { step87::replay(rejected, c.name, full, sim); };
    sim.transfers.front().hops.front().request_round.reset();
    rejects<std::invalid_argument>(invalid, "missing round accepted");
    sim.transfers.front().hops.front().request_round = 0;
    ++sim.transfers.front().route_links[0];
    rejects<std::invalid_argument>(invalid, "route and hop disagree");
    --sim.transfers.front().route_links[0];
    full.plan.execution_order.back().pop_back();
    rejects<std::invalid_argument>(invalid, "incomplete slot accepted");
    full.plan.execution_order.back().push_back(4);
    full.trials.clear();
    rejects<std::invalid_argument>(invalid, "light output accepted");
    check(rejected.str().empty(), "invalid block partially written");
}

void shared_endpoint() {
    step45::Case c;
    c.dag.add_task(1, 1);
    c.dag.add_task(1, 2);
    c.dag.add_dependency(0, 1, 5);
    c.net.add_node("shared");
    c.ps.add_processor(3, 1, 0);
    c.ps.add_processor(1, 2, 0);
    const auto full = FullTcaHeftScheduler{}.schedule(c.dag, c.ps, c.net, c.costs());
    const auto sim = Simulator{}.run(c.dag, c.ps, c.net, full.plan);
    std::ostringstream out;
    step87::replay(out, "local", full, sim);
    const auto text = out.str();
    check(text.find("\nreserve 0 0 1 0 5 0 0\n") != std::string::npos &&
          text.find("\ntransfer 0 0 1 0 5 0 0\n") != std::string::npos &&
          text.find("\nhop ") == std::string::npos, "zero-hop record lost");
    const auto tail = text.rfind("\nend ");
    check(tail != std::string::npos && std::stod(text.substr(tail + 5)) == sim.makespan_s,
          "time failed to round trip");
    rejects<std::invalid_argument>([&] { step87::replay(out, "x\nend 0", full, sim); },
                                   "ambiguous id");
    out.setstate(std::ios::badbit);
    rejects<std::ios_base::failure>([&] { step87::replay(out, "local", full, sim); },
                                    "write error swallowed");
}
}  // namespace

int main() try {
    hand_checked_timeline();
    shared_endpoint();
    std::cout << "verified Step 8.7 Full schedule and replay archive\n";
    return 0;
} catch (const std::exception& e) {
    std::cerr << e.what() << '\n';
    return 1;
}
