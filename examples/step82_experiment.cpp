#include "step82_audit.h"
#include "step82_design.h"
#include "record_csv.h"
#include "step6_cases.h"
#include "verify_pruning.h"
#include "hcds/simulator.h"

#include <chrono>
#include <iostream>
#include <limits>
#include <tuple>

namespace step82 {
using namespace hcds;
using records::Csv;
using test::check;
using step45::Case;
using Clock = std::chrono::steady_clock;
using Ns = std::chrono::nanoseconds;
static_assert(Clock::is_steady);

struct Evidence {
    Csv audit, positions, trials;
    explicit Evidence(const std::filesystem::path& dir)
        : audit(dir / "audit.csv",
                "case,method,output,routing,feasible,evaluated,records,lower,capacity,slot,zero,numeric,tasks,reservations,hops,makespan_s,status"),
          positions(dir / "positions.csv", position_header),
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
                    n.zero_fallback, n.numeric_fallback);
}

void same_screening(const SpTcaHeftResult& ref, const SpTcaHeftResult& other) {
    check(count_key(ref.counts) == count_key(other.counts) &&
          ref.audit.size() == other.audit.size(), "audit counts changed");
    auto decision = [](const ScreeningRecord& r) {
        return std::tie(r.task, r.processor, r.action, r.lower_bound_s, r.incumbent_s, r.checks);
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
    std::array<SpTcaHeftResult, names.size()> reference;

    Run run(Variant v, bool audit) const {
        const PlanningOptions options{v.detail, v.cache};
        if (v.method == 0) {
            const auto start = Clock::now();
            auto plan = FullTcaHeftScheduler{}.schedule(c.dag, c.ps, c.net, costs, options);
            const auto stop = Clock::now();
            PruningCounts counts{};
            counts.feasible = counts.evaluated = plan.completed_trials;
            return {{std::move(plan), counts, {}}, std::chrono::duration_cast<Ns>(stop - start).count()};
        }
        const auto level = levels.at(v.method);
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
    explicit Study(const Case& input) : c(input), costs(c.costs()) {
        for (std::size_t m = 0; m < names.size(); ++m)
            reference[m] = run({m, true, false}, true).result;
    }

    void audit(Evidence& out) const {
        const auto& full = reference[0].schedule;
        const auto base = replay(c, full.plan);
        const auto disabled = SpTcaHeftScheduler{}.schedule(c.dag, c.ps, c.net, costs, Level::Disabled);
        test::identical(full, base, disabled.schedule, replay(c, disabled.schedule.plan));
        for (std::size_t m = 0; m < names.size(); ++m) {
            const auto& ref = reference[m];
            const auto& s = ref.schedule;
            if (m) {
                const auto sim = replay(c, s.plan);
                if (m == 1) test::identical(full, base, s, sim);
                audit_positions(out.positions.file, c, full, base, ref, sim, names[m]);
            }
            // 相同的试排明细只归档一次，下面逐项核对各输出模式。
            for (TaskId i : s.scheduling_order) {
                for (auto& x : s.trials.at(i)) {
                    out.trials.row(c.name, names[m], i, x.processor_id,
                                   x.data_ready_time_s, x.start_time_s, x.finish_time_s);
                }
            }
            for (bool cache : {false, true}) {
                for (bool detail : {false, true}) {
                    const Variant v{m, detail, cache};
                    const auto audited = run(v, true).result;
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
                    out.audit.row(c.name, names[m], v.output(), v.routing(), n.feasible, n.evaluated,
                                  records, n.by_lower_bound, n.by_capacity, n.by_slot, n.zero_fallback,
                                  n.numeric_fallback, plan.scheduling_order.size(), plan.reservations.size(),
                                  hops, base.makespan_s, "ok");
                }
            }
        }
    }

    void time_pairs(Csv& csv, unsigned process, std::mt19937& rng, Ns::rep resolution) const {
        auto pairs = comparisons();
        permute(pairs, rng);
        std::size_t id = 0;
        for (const auto& pair : pairs) {
            ++id;
            const auto orders = balanced_orders(rng);
            const auto a = pair.a.label(), b = pair.b.label();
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

void execute(const std::filesystem::path& dir, const std::string& action) {
    auto cases = development();
    if (action == "smoke") cases = {cases.at(0), cases.at(74), cases.at(80)};
    std::filesystem::create_directories(dir);
    std::string current;
    try {
        if (action == "audit" || action == "smoke") {
            Evidence out(dir);
            for (const auto& c : cases) {
                current = c.name;
                Study(c).audit(out);
            }
            out.close();
            std::cout << "verified " << cases.size() << " inputs, 20 variants each\n";
            return;
        }
        if (action != "1" && action != "2") throw std::invalid_argument("invalid process");
        const unsigned process = action == "1" ? 1u : 2u;
        std::mt19937 rng(seed + process);
        permute(cases, rng);
        const auto tick = clock_resolution();
        Csv meta(dir / ("clock" + action + ".csv"), "process,seed,resolution_ns,clock_num,clock_den");
        meta.row(action, seed + process, tick, Clock::period::num, Clock::period::den);
        meta.file.close();
        Csv rows(dir / ("timings" + action + ".csv"),
                 "case,process,pair,round,order,a,b,a_ns,b_ns,a_trials,b_trials,status");
        for (const auto& c : cases) {
            current = c.name;
            Study(c).time_pairs(rows, process, rng, tick);
        }
        rows.file.close();
        std::cout << "timed " << cases.size() << " inputs, process " << process << '\n';
    } catch (const std::exception& ex) {
        throw std::runtime_error(action + " " + current + " " + ex.what());
    }
}

}  // namespace step82

int main(int argc, char** argv) try {
    if (argc != 3) throw std::invalid_argument("usage: step82_experiment DIR audit|1|2|smoke");
    step82::execute(argv[1], argv[2]);
    return 0;
} catch (const std::exception& ex) {
    std::cerr << ex.what() << '\n';
    return 1;
}
