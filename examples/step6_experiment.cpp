#include "step6_measurements.h"
#include "hcds/cpop_scheduler.h"
#include "hcds/fcfs_scheduler.h"
#include "hcds/heft_scheduler.h"

#include <chrono>
#include <set>
#include <type_traits>

namespace {
using namespace step6;
using Level = PruningLevel;
using Clock = std::chrono::steady_clock;
using Ns = std::chrono::nanoseconds;
enum class Mode { Full, Fcfs, Heft, Cpop, NoQueue, Topo, Placement, Pruned };

struct Method {
    const char* name;
    Mode mode;
    Rule rule = Rule::Disabled;
    Level level = Level::Disabled;
};
constexpr Method methods[] = {
    {"full", Mode::Full}, {"fcfs", Mode::Fcfs}, {"heft", Mode::Heft}, {"cpop", Mode::Cpop},
    {"no_queue", Mode::NoQueue}, {"topo", Mode::Topo}, {"joint", Mode::Placement, Rule::Joint},
    {"x_only", Mode::Placement, Rule::XOnly}, {"j_only", Mode::Placement, Rule::JoinOnly},
    {"planned", Mode::Placement, Rule::PlannedOrder}, {"no_slots", Mode::Placement, Rule::IgnoreSlots},
    {"shared", Mode::Placement, Rule::SharedOnly},
    {"ordered", Mode::Pruned, Rule::Disabled, Level::Ordered},
    {"lower", Mode::Pruned, Rule::Disabled, Level::NoQueue},
    {"capacity", Mode::Pruned, Rule::Disabled, Level::Capacity},
    {"slot", Mode::Pruned, Rule::Disabled, Level::SlotDeadline}
};
constexpr auto count = std::size(methods);

struct Study {
    Input input;
    std::array<SimulationPlan, count> plans;
    std::array<std::size_t, count> trials{};
};

// Use identical entry points in the audited and timed runs. The caller decides
// where to put the clock, before inspecting or destroying the returned object.
template<class Consume>
void dispatch(const Method& m, const Case& c, const StaticCommunicationCosts& costs,
              bool audit, Consume consume) {
    const auto& g = c.dag;
    const auto& p = c.ps;
    const auto& net = c.net;
    switch (m.mode) {
    case Mode::Full: return consume([&] { return FullTcaHeftScheduler{}.schedule(g, p, net, costs); });
    case Mode::Fcfs: return consume([&] { return FcfsScheduler{}.schedule(g, p); });
    case Mode::Heft: return consume([&] { return HeftScheduler{}.schedule(g, p, costs); });
    case Mode::Cpop: return consume([&] { return CpopScheduler{}.schedule(g, p, costs); });
    case Mode::NoQueue: return consume([&] { return TopologyNoQueueScheduler{}.schedule(g, p, net, costs); });
    case Mode::Topo: return consume([&] { return full_topological_control(g, p, net, costs); });
    case Mode::Placement:
        return consume([&] { return JointPlacementScheduler{}.schedule(g, p, net, costs, m.rule); });
    case Mode::Pruned:
        return consume([&] { return SpTcaHeftScheduler{}.schedule(g, p, net, costs, m.level, audit); });
    }
    throw std::logic_error("unknown method");
}

template<class R>
const auto& underlying(const R& r) {
    if constexpr (std::is_same_v<R, SpTcaHeftResult> || std::is_same_v<R, JointPlacementResult>)
        return r.schedule;
    else return r;
}
template<class R>
const SimulationPlan& mapping(const R& r) {
    if constexpr (std::is_same_v<R, SimulationPlan>) return r;
    else return underlying(r).plan;
}

void verify(Output& out, Study& study) {
    const auto& input = study.input;
    const auto& c = input.c;
    const auto costs = c.costs();
    if (input.family == "B") validate_sync(c, input.shape, input.rounds);
    const auto full = FullTcaHeftScheduler{}.schedule(c.dag, c.ps, c.net, costs);
    const auto base = replay(c, full.plan);
    study.plans[0] = full.plan;
    study.trials[0] = test::trial_count(full);
    write_result(out, c, "full", base, full, full.predicted_makespan, study.trials[0]);
    const auto disabled = JointPlacementScheduler{}.schedule(c.dag, c.ps, c.net, costs, Rule::Disabled);
    test::identical(full, base, disabled.schedule, replay(c, disabled.schedule.plan));
    paired_prefixes(out, c, costs, full, base);

    bool wrote_full = false;
    std::vector<ProcessorId> joint, x_only;
    for (std::size_t i = 1; i < count; ++i) {
        const auto& m = methods[i];
        try {
            dispatch(m, c, costs, true, [&](auto run) {
                const auto result = run();
                using R = std::decay_t<decltype(result)>;
                const auto& plan = mapping(result);
                const auto& s = underlying(result);
                study.plans[i] = plan;
                const auto sim = replay(c, plan);
                std::optional<double> estimate;
                std::optional<std::size_t> tried;
                if constexpr (!std::is_same_v<R, SimulationPlan>) estimate = s.predicted_makespan;
                if constexpr (std::is_same_v<std::decay_t<decltype(s)>, TcaHeftResult>) {
                    study.trials[i] = test::trial_count(s);
                    tried = study.trials[i];
                }
                if constexpr (std::is_same_v<R, SpTcaHeftResult>) {
                    const auto loss = test::verify_pruning(full, base, result, sim);
                    if (m.level == Level::Ordered) test::identical(full, base, s, sim);
                    const auto& a = result.counts;
                    out.pruning.row(c.name, m.name, a.feasible, a.evaluated, a.by_lower_bound,
                                    a.by_capacity, a.by_slot, a.zero_fallback, a.numeric_fallback, loss);
                }
                if constexpr (std::is_same_v<R, JointPlacementResult>) {
                    if (m.rule == Rule::Joint) joint = plan.processor_for_task;
                    if (m.rule == Rule::XOnly) x_only = plan.processor_for_task;
                    decisions(out, c, m.name, result);
                    if (plan.processor_for_task != full.plan.processor_for_task) {
                        if (!wrote_full) trace(out, c, "full", full, base);
                        wrote_full = true;
                        trace(out, c, m.name, s, sim);
                    }
                }
                write_result(out, c, m.name, sim, full, estimate, tried);
            });
        } catch (const std::exception& ex) {
            throw std::runtime_error(std::string(m.name) + " " + ex.what());
        }
    }
    const auto diag = diagnose_full(c.dag, c.ps, c.net, full, base);
    std::vector<std::size_t> degree(c.dag.tasks().size());
    for (const auto& edges : c.dag.adjacency()) for (const auto& e : edges) ++degree[e.to];
    std::size_t exposed = 0, on_chain = 0;
    for (const auto& e : diag.inputs) {
        if (degree[e.destination] > 1 && e.exposed_wait_s > 0) {
            ++exposed;
            on_chain += e.on_finish_chain;
        }
    }
    std::optional<TaskId> first;
    for (auto id : full.scheduling_order) {
        if (joint.at(id) != x_only.at(id)) {
            first = id;
            break;
        }
    }
    out.diagnostic.row(c.name, diag.reversals.size(), exposed, on_chain, first);
    // Strict online binding and simulation are inseparable. Do not time it as a static planner.
    const auto online = StrictFcfsScheduler{}.run(c.dag, c.ps, c.net);
    write_result(out, c, "strict", online, full);
    std::ostringstream tasks;
    tasks << std::setprecision(17);
    for (const auto& t : online.tasks) tasks << t.processor_id << '=' << t.start_time_s << '|';
    out.online.row(c.name, tasks.str());
}

void time_methods(Csv& csv, const Study& study, std::size_t offset) {
    const auto& c = study.input.c;
    const auto costs = c.costs();
    std::array<std::array<Ns::rep, 5>, count> values{};
    for (std::size_t r = 0; r < 5; ++r) {
        for (std::size_t col = 0; col < count; ++col) {
            const auto m = (offset * 7 + r * 3 + col) % count;
            dispatch(methods[m], c, costs, false, [&](auto run) {
                const auto start = Clock::now();
                const auto result = run();
                const auto end = Clock::now();
                values[m][r] = std::chrono::duration_cast<Ns>(end - start).count();
                const auto& plan = mapping(result);
                const auto& expected = study.plans[m];
                check(plan.processor_for_task == expected.processor_for_task &&
                      plan.execution_order == expected.execution_order, "timed plan changed");
                const auto& s = underlying(result);
                if constexpr (std::is_same_v<std::decay_t<decltype(s)>, TcaHeftResult>) {
                    check(test::trial_count(s) == study.trials[m], "timed trial count changed");
                }
            });
        }
    }
    for (std::size_t i = 0; i < count; ++i) {
        auto sorted = values[i];
        std::sort(sorted.begin(), sorted.end());
        const auto& v = values[i];
        csv.row(c.name, methods[i].name, v[0], v[1], v[2], v[3], v[4], sorted[2]);
    }
}

std::vector<Study> load(const std::string& split) {
    std::set<std::string> ids;
    if (split != "smoke") {
        std::string name;
        while (std::cin >> name) check(ids.insert(name).second, "duplicate selection");
    }
    std::vector<Study> selected;
    auto visit = [&](Input input) {
        if (split == "smoke" || ids.erase(input.c.name)) selected.push_back({std::move(input), {}, {}});
    };
    if (split == "smoke") for_seed(6100, visit);
    else if (split == "dev") {
        for (unsigned seed : {6100u, 6101u}) for_seed(seed, visit);
    } else if (split == "holdout") {
        for (unsigned seed = 0; seed < 10; ++seed) for_seed(seed, visit);
    } else throw std::invalid_argument("unknown split");
    check(ids.empty() && !selected.empty(), "wrong split or missing input manifest");
    return selected;
}
}  // namespace

int main(int argc, char** argv) try {
    if (argc < 3 || argc > 4 || (argc == 4 && std::string(argv[3]) != "--verify-only")) {
        throw std::invalid_argument("usage: step6_experiment OUTPUT SPLIT [--verify-only]");
    }
    auto selected = load(argv[2]);
    const std::filesystem::path dir(argv[1]);
    std::filesystem::create_directories(dir);
    Output out(dir);
    bool failed = false;
    Csv failures(dir / "failures.csv", "case,description");
    for (auto& study : selected) {
        try {
            verify(out, study);
        } catch (const std::exception& e) {
            std::string message = e.what();
            std::replace(message.begin(), message.end(), ',', ' ');
            failures.row(study.input.c.name, message);
            std::cerr << study.input.c.name << " " << message << '\n';
            failed = true;
        }
    }
    failures.file.close();
    out.close();
    if (failed) throw std::runtime_error("verification failed, timing suppressed");
    std::cout << "verified " << selected.size() << " inputs, " << count + 1 << " methods\n" << std::flush;
    if (argc == 4) return 0;
    Csv timings(dir / "timings.csv", "case,mode,t1_ns,t2_ns,t3_ns,t4_ns,t5_ns,median_ns");
    for (std::size_t k = 0; k < selected.size(); ++k) time_methods(timings, selected[k], k);
    timings.file.close();
    std::cout << "timed " << selected.size() * count * 5 << " fresh schedules\n";
    return 0;
} catch (const std::exception& e) {
    std::cerr << e.what() << '\n';
    return 1;
}
