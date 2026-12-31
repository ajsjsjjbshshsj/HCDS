#include "step82_audit.h"
#include "step83_design.h"
#include "step83_audit.h"
#include "step84_audit.h"
#include "step84_design.h"
#include "step85_design.h"
#include "step85_audit.h"
#include "record_csv.h"
#include "step6_cases.h"
#include "verify_pruning.h"
#include "hcds/simulator.h"

#include <chrono>
#include <iostream>
#include <limits>
#include <tuple>
#include <sstream>

namespace step82 {
using namespace hcds;
using records::Csv;
using test::check;
using step45::Case;
using Clock = std::chrono::steady_clock;
using Ns = std::chrono::nanoseconds;
static_assert(Clock::is_steady);

enum class Stage { Fair, Frontier, Windows, Adaptive };

std::size_t method_count(Stage stage) {
    if (stage == Stage::Adaptive) return step85::names.size();
    if (stage == Stage::Windows) return step84::names.size();
    return stage == Stage::Frontier ? step83::names.size() : names.size();
}

struct Evidence {
    Csv audit, positions, trials;
    Evidence(const std::filesystem::path& dir, Stage stage)
        : audit(dir / "audit.csv",
                stage == Stage::Adaptive ?
                "case,method,output,routing,feasible,evaluated,records,lower,capacity,slot,zero,numeric,"
                "subwindow,envelopes,windows,queries,peak_bytes,ambiguous,shared,multiple,propagations,"
                "delayed,searches,hits,trial_hops,tasks,reservations,hops,makespan_s,"
                "feature_ns,decision_ns,pressure_ns,check_ns,status" :
                stage == Stage::Windows ?
                "case,method,output,routing,feasible,evaluated,records,lower,capacity,slot,zero,numeric,"
                "subwindow,envelopes,windows,queries,peak_bytes,ambiguous,shared,multiple,propagations,"
                "delayed,searches,hits,trial_hops,tasks,reservations,hops,makespan_s,status" :
                stage == Stage::Frontier ?
                "case,method,output,routing,feasible,evaluated,records,lower,capacity,slot,zero,numeric,"
                "pre,stop,unsafe,memory,unreachable,queries,searches,hits,entries,cache_build_ns,"
                "prepared_hops,trial_hops,partial_hops,tasks,reservations,hops,makespan_s,status" :
                "case,method,output,routing,feasible,evaluated,records,lower,capacity,slot,zero,numeric,tasks,reservations,hops,makespan_s,status"),
          positions(dir / "positions.csv", stage == Stage::Adaptive ? step85::position_header :
                    stage == Stage::Windows ? step84::position_header :
                    stage == Stage::Frontier ? step83::position_header : position_header),
          trials(dir / "trials.csv", "case,method,task,processor,ready_s,start_s,eft_s") {}
    void close() {
        audit.file.close();
        positions.file.close();
        trials.file.close();
    }
};

SimulationResult replay(const Case& c, const SimulationPlan& plan) {
    return Simulator{}.run(c.dag, c.ps, c.net, plan);
}

auto count_key(const PruningCounts& n) {
    return std::tie(n.feasible, n.evaluated, n.by_lower_bound, n.by_capacity, n.by_slot,
                    n.zero_fallback, n.numeric_fallback, n.by_pre, n.by_stop, n.unsafe);
}

void same_screening(const SpTcaHeftResult& ref, const SpTcaHeftResult& other) {
    check(count_key(ref.counts) == count_key(other.counts) &&
          ref.audit.size() == other.audit.size(), "audit counts changed");
    auto decision = [](const ScreeningRecord& r) {
        return std::tie(r.task, r.processor, r.action, r.lower_bound_s, r.incumbent_s, r.checks,
                        r.initial_s, r.certified, r.processed_hops, r.partial_ready_s, r.partial_bound_s,
                        r.subwindow, r.bin1, r.bin2, r.on1, r.on2);
    };
    auto proof = [](const CapacityProof& p) {
        return std::tie(p.link, p.latest_start_upper_s, p.window_start_s, p.window_end_s,
                        p.demand_lower_s, p.available_upper_s);
    };
    for (std::size_t i = 0; i < ref.audit.size(); ++i) {
        const auto& a = ref.audit[i];
        const auto& b = other.audit[i];
        check(decision(a) == decision(b) && bool(a.proof) == bool(b.proof) &&
              (!a.proof || proof(*a.proof) == proof(*b.proof)), "screening changed");
    }
}

// 各端点均只计一次完整调度调用。重放、比较、序列化都在两端返回后进行。
struct Run {
    SpTcaHeftResult result;
    Ns::rep ns;
};

class Study {
    const Case& c;
    const StaticCommunicationCosts costs;
    const Stage stage;
    std::vector<SpTcaHeftResult> reference;

    const char* name(std::size_t m) const {
        if (stage == Stage::Adaptive) return step85::names.at(m);
        return stage == Stage::Windows ? step84::names.at(m) : step83::names.at(m);
    }

    std::string label(Variant v) const {
        return std::string(name(v.method)) + "." + v.output() + "." + v.routing();
    }

    Run run(Variant v, bool audit, PlanningWork* work = nullptr) const {
        const PlanningOptions options{v.detail, v.cache, work};
        if (v.method == 0) {
            const auto start = Clock::now();
            auto plan = FullTcaHeftScheduler{}.schedule(c.dag, c.ps, c.net, costs, options);
            const auto stop = Clock::now();
            PruningCounts counts{};
            counts.feasible = counts.evaluated = plan.completed_trials;
            return {{std::move(plan), counts, {}}, std::chrono::duration_cast<Ns>(stop - start).count()};
        }
        if (stage == Stage::Frontier && v.method >= levels.size()) {
            const bool pre = v.method == 6 || v.method == 8;
            const bool early_stop = v.method == 7 || v.method == 8;
            const auto start = Clock::now();
            auto sp = FrontierScheduler{}.schedule(c.dag, c.ps, c.net, costs, pre, early_stop, audit, options);
            const auto stop = Clock::now();
            return {std::move(sp), std::chrono::duration_cast<Ns>(stop - start).count()};
        }
        const auto level = stage == Stage::Adaptive ? step85::levels.at(v.method) :
                           stage == Stage::Windows ? step84::levels.at(v.method) : levels.at(v.method);
        const auto start = Clock::now();
        auto sp = SpTcaHeftScheduler{}.schedule(c.dag, c.ps, c.net, costs, level, audit, options);
        const auto stop = Clock::now();
        return {std::move(sp), std::chrono::duration_cast<Ns>(stop - start).count()};
    }

    // 在计时外消费所有获选字段，明细逐项比较，轻量输出不允许先生成再清空。
    std::size_t verify(Variant v, const SpTcaHeftResult& result) const {
        const auto& ref = reference[v.method];
        const auto& plan = result.schedule;
        test::identical_commits(ref.schedule, plan);
        check(count_key(result.counts) == count_key(ref.counts) &&
              plan.completed_trials == ref.counts.evaluated, "evaluated count changed");
        if (v.detail) {
            test::identical_trials(ref.schedule, plan);
            check(test::trial_count(plan) == plan.completed_trials, "lost trials");
            return plan.completed_trials;
        }
        check(plan.trials.empty(), "unexpected light output");
        return 0;
    }

public:
    Study(const Case& input, Stage experiment)
        : c(input), costs(c.costs()), stage(experiment), reference(method_count(stage)) {
        for (std::size_t m = 0; m < reference.size(); ++m)
            reference[m] = run({m, true, false}, true).result;
    }

    void audit(Evidence& out) const {
        const auto& full = reference[0].schedule;
        const auto base = replay(c, full.plan);
        std::size_t memory = 0;
        for (const auto& task : c.dag.tasks())
            for (ProcessorId p = 0; p < c.ps.size(); ++p)
                memory += !c.ps.is_memory_feasible(p, task.memory_demand_mb);
        const auto unreachable = c.dag.tasks().size() * c.ps.size() - memory - full.completed_trials;
        const auto disabled = SpTcaHeftScheduler{}.schedule(c.dag, c.ps, c.net, costs, Level::Disabled);
        test::identical(full, base, disabled.schedule, replay(c, disabled.schedule.plan));
        for (std::size_t m = 0; m < reference.size(); ++m) {
            const auto& ref = reference[m];
            const auto& s = ref.schedule;
            if (m) {
                const auto sim = replay(c, s.plan);
                if (m == 1) test::identical(full, base, s, sim);
                if (stage == Stage::Adaptive && m >= 7) {
                    step85::audit_positions(out.positions.file, c, full, base, reference, sim, m);
                } else if ((stage == Stage::Windows || stage == Stage::Adaptive) && m >= names.size()) {
                    // 新阶段仍独立核验 tight、fast 作为跳过检查的同前缀对照。
                    std::ostringstream discard;
                    std::ostream& stream = stage == Stage::Adaptive
                        ? static_cast<std::ostream&>(discard) : out.positions.file;
                    step84::audit_positions(stream, c, full, base, ref, sim, name(m));
                    // 两种释放界都对照逐窗枚举。允许同一位置选取不同的严格证据。
                    const auto level = stage == Stage::Adaptive ? step85::levels.at(m) : step84::levels.at(m);
                    if (level == Level::Fast || level == Level::PropagateFast) {
                        const auto oracle = SpTcaHeftScheduler{}.schedule(c.dag, c.ps, c.net, costs,
                            level == Level::Fast ? Level::Exhaustive : Level::PropagateExhaustive, true);
                        test::verify_pruning(full, base, oracle, replay(c, oracle.schedule.plan));
                        test::identical_trials(s, oracle.schedule);
                        check(count_key(oracle.counts) == count_key(ref.counts), "enumeration mismatch");
                    }
                } else if (m >= names.size()) {
                    step83::audit_positions(out.positions.file, c, full, base, ref, sim, name(m));
                } else if (stage != Stage::Fair) {
                    // 老方法仍完整复核，历史审计有自己的表头，不混入新表。
                    std::ostringstream discard;
                    audit_positions(discard, c, full, base, ref, sim, names[m]);
                } else {
                    audit_positions(out.positions.file, c, full, base, ref, sim, names[m]);
                }
            }
            // 相同的试排明细只归档一次，下面逐项核对各输出模式。
            for (TaskId i : s.scheduling_order) {
                for (auto& x : s.trials.at(i)) {
                    out.trials.row(c.name, name(m), i, x.processor_id,
                                   x.data_ready_time_s, x.start_time_s, x.finish_time_s);
                }
            }
            for (bool cache : {false, true}) {
                for (bool detail : {false, true}) {
                    const Variant v{m, detail, cache};
                    PlanningWork w;
                    const auto audited = run(v, true, stage != Stage::Fair ? &w : nullptr).result;
                    same_screening(ref, audited);
                    verify(v, audited);
                    const auto timed_mode = run(v, false).result;
                    check(timed_mode.audit.empty(), "audit active in timing");
                    const auto records = verify(v, timed_mode);
                    const auto& plan = timed_mode.schedule;
                    test::identical_replay(base, replay(c, plan.plan));
                    const auto& n = timed_mode.counts;
                    std::size_t hops = 0;
                    for (const auto& x : plan.reservations) hops += x.hops.size();
                    if (stage == Stage::Windows || stage == Stage::Adaptive) {
                        auto emit = [&](auto... diagnostics) {
                            out.audit.row(c.name, name(m), v.output(), v.routing(), n.feasible, n.evaluated,
                                          records, n.by_lower_bound, n.by_capacity, n.by_slot, n.zero_fallback,
                                          n.numeric_fallback, w.subwindow, w.envelopes, w.windows, w.calendar_queries,
                                          w.peak_bytes, w.ambiguous, w.shared, w.multiple, w.propagations, w.delayed,
                                          w.searches, w.hits, w.trial_hops, plan.scheduling_order.size(),
                                          plan.reservations.size(), hops, base.makespan_s, diagnostics..., "ok");
                        };
                        if (stage == Stage::Adaptive)
                            emit(w.feature_ns, w.decision_ns, w.pressure_ns, w.check_ns);
                        else
                            emit();
                        continue;
                    }
                    if (stage == Stage::Frontier) {
                        out.audit.row(c.name, step83::names[m], v.output(), v.routing(), n.feasible, n.evaluated,
                                      records, n.by_lower_bound, n.by_capacity, n.by_slot, n.zero_fallback,
                                      n.numeric_fallback, n.by_pre, n.by_stop, n.unsafe, memory, unreachable,
                                      w.queries, w.searches, w.hits, w.entries, w.cache_build_ns,
                                      w.prepared_hops, w.trial_hops, w.partial_hops,
                                      plan.scheduling_order.size(), plan.reservations.size(), hops, base.makespan_s, "ok");
                        continue;
                    }
                    out.audit.row(c.name, names[m], v.output(), v.routing(), n.feasible, n.evaluated,
                                  records, n.by_lower_bound, n.by_capacity, n.by_slot, n.zero_fallback,
                                  n.numeric_fallback, plan.scheduling_order.size(), plan.reservations.size(),
                                  hops, base.makespan_s, "ok");
                }
            }
        }
    }

    void time_pairs(Csv& csv, unsigned process, std::mt19937& rng, Ns::rep resolution) const {
        auto pairs = stage == Stage::Adaptive ? step85::comparisons() :
                     stage == Stage::Windows ? step84::comparisons() :
                     stage == Stage::Frontier ? step83::comparisons() : comparisons();
        permute(pairs, rng);
        std::size_t id = 0;
        for (const auto& pair : pairs) {
            ++id;
            const auto orders = balanced_orders(rng);
            const auto a = label(pair.a), b = label(pair.b);
            // 每对先按与首轮相反的次序预热一遍。保留两份结果直到第二端返回，
            // 避免两次计时之间做校验、文件输出或销毁第一份返回值。
            for (std::size_t r = 0; r <= orders.size(); ++r) {
                const bool ab = r == 0 ? !orders.front() : orders[r - 1];
                const auto first = run(ab ? pair.a : pair.b, false);
                const auto second = run(ab ? pair.b : pair.a, false);
                const auto& x = ab ? first : second;
                const auto& y = ab ? second : first;
                const auto a_trials = verify(pair.a, x.result);
                const auto b_trials = verify(pair.b, y.result);
                if (r) {
                    const bool valid = x.ns >= resolution && y.ns >= resolution;
                    csv.row(c.name, process, id, r, ab ? "AB" : "BA", a, b, x.ns, y.ns,
                            a_trials, b_trials, valid ? "ok" : "below_resolution");
                }
            }
        }
    }
};

Ns::rep clock_resolution() {
    // 测量本进程能观察到的最小正增量，不将量化为零的值参与除法。
    auto resolution = std::numeric_limits<Ns::rep>::max();
    auto last = Clock::now();
    for (int i = 0; i < 100000; ++i) {
        const auto now = Clock::now();
        const auto gap = std::chrono::duration_cast<Ns>(now - last).count();
        if (gap > 0) resolution = std::min(resolution, gap);
        last = now;
    }
    check(resolution != std::numeric_limits<Ns::rep>::max(), "unusable steady clock");
    return resolution;
}

std::vector<Case> development() {
    std::vector<Case> cases;
    for (const auto s : {6100u, 6101u}) {
        step6::for_seed(s, [&](step6::Input x) { cases.push_back(std::move(x.c)); });
    }
    check(cases.size() == 176, "development split changed");
    return cases;
}

void execute(const std::filesystem::path& dir, const std::string& action, Stage stage) {
    auto cases = development();
    if (action == "smoke") cases = {cases.at(0), cases.at(74), cases.at(80)};
    std::filesystem::create_directories(dir);
    std::string current;
    try {
        if (action == "audit" || action == "smoke") {
            Evidence out(dir, stage);
            for (const auto& c : cases) {
                current = c.name;
                Study(c, stage).audit(out);
            }
            out.close();
            std::cout << "verified " << cases.size() << " inputs, " << 4 * method_count(stage) << " variants each\n";
            return;
        }
        if (action != "1" && action != "2") throw std::invalid_argument("invalid process");
        const unsigned process = action == "1" ? 1u : 2u;
        const auto process_seed = (stage == Stage::Adaptive ? step85::seed :
                                   stage == Stage::Windows ? step84::seed :
                                   stage == Stage::Frontier ? step83::seed : seed) + process;
        std::mt19937 rng(process_seed);
        permute(cases, rng);
        const auto tick = clock_resolution();
        Csv meta(dir / ("clock" + action + ".csv"), "process,seed,resolution_ns,clock_num,clock_den");
        meta.row(action, process_seed, tick, Clock::period::num, Clock::period::den);
        meta.file.close();
        Csv rows(dir / ("timings" + action + ".csv"),
                 "case,process,pair,round,order,a,b,a_ns,b_ns,a_trials,b_trials,status");
        for (const auto& c : cases) {
            current = c.name;
            Study(c, stage).time_pairs(rows, process, rng, tick);
        }
        rows.file.close();
        std::cout << "timed " << cases.size() << " inputs, process " << process << '\n';
    } catch (const std::exception& ex) {
        throw std::runtime_error(action + " " + current + " " + ex.what());
    }
}

}  // namespace step82

int main(int argc, char** argv) try {
    auto stage = step82::Stage::Fair;
    if (argc == 4 && std::string(argv[3]) == "--step85") stage = step82::Stage::Adaptive;
    else if (argc == 4 && std::string(argv[3]) == "--step84") stage = step82::Stage::Windows;
    else if (argc == 4 && std::string(argv[3]) == "--step83") stage = step82::Stage::Frontier;
    else if (argc != 3)
        throw std::invalid_argument("usage: step82_experiment DIR audit|1|2|smoke [--step83|--step84|--step85]");
    step82::execute(argv[1], argv[2], stage);
    return 0;
} catch (const std::exception& ex) {
    std::cerr << ex.what() << '\n';
    return 1;
}
