#include "step86_cases.h"
#include "step85_audit.h"
#include "record_csv.h"
#include "hcds/simulator.h"

#include <chrono>
#include <iostream>
#include <numeric>

namespace step86 {
using namespace hcds;
using test::check;
using records::Csv;
using Clock = std::chrono::steady_clock;
using Ns = std::chrono::nanoseconds;
using Result = SpTcaHeftResult;
using L = PruningLevel;

enum Method { Full, Lower, Capacity, Tight, Packed, Fast, Single, Multi, Relax, Count };
constexpr std::array<L, Count> levels{L::Disabled,L::NoQueue,L::Capacity,L::Tight,L::Packed,L::Fast,
                                      L::Single,L::Multi,L::Relax};
constexpr std::array<const char*, Count> names{
    "full","lower","capacity","tight","packed","fast","single","multi","relax"};
using Pair = std::pair<Method, Method>;
constexpr std::array<Pair, 14> pairs{{
    {Full,Capacity},{Full,Fast},{Full,Multi},{Lower,Capacity},{Capacity,Fast},{Capacity,Multi},
    {Tight,Packed},{Packed,Fast},{Tight,Fast},{Single,Multi},{Single,Relax},{Fast,Multi},
    {Full,Relax},{Full,Packed}}};

struct Evidence {
    Csv summary, work, positions;
    explicit Evidence(const std::filesystem::path& dir)
      : summary(dir/"inputs.csv", "case,group,family,topology,arrival,speed,layout,seed,tasks,edges,"
                "processors,degree,max_indegree,target,actual,latency,work_mi,bytes,shared_edges,"
                "queued_hops,wait_s,makespan_s,primary"),
        work(dir/"audit.csv", "case,method,feasible,evaluated,records,lower,capacity,zero,numeric,"
             "subwindow,envelopes,windows,queries,peak_bytes,shared,multiple,searches,hits,trial_hops,"
             "feature_ns,decision_ns,check_ns,makespan_s,status"),
        positions(dir/"positions.csv", "case,prefix,task,processor,visit,winner,incumbent_s,lower_s,"
                  "eft_s,lower,capacity,tight,fast,multi,relax,bin,shared,indegree,tight_numeric") {}
    void close() {
        summary.file.close();
        work.file.close();
        positions.file.close();
    }
};

// 冻结实际输入，而非只保存生成种子。链路和邻接表的插入顺序影响并列。
void serialize(std::ostream& out, const step45::Case& c) {
    out << "case " << c.name << '\n' << "rank " << c.bandwidth << '\n';
    for (const auto& t : c.dag.tasks())
        out << "task " << t.id << ' ' << t.workload_mi << ' ' << t.memory_demand_mb << '\n';
    for (const auto& t : c.dag.tasks())
        for (const auto& e : c.dag.adjacency()[t.id])
            out << "edge " << t.id << ' ' << e.to << ' ' << e.data_size_bytes << '\n';
    for (ProcessorId i = 0; i < c.ps.size(); ++i) {
        const auto& p = c.ps.get_processor(i);
        out << "processor " << i << ' ' << p.network_node_id << ' ' << p.compute_speed_mi_per_s
            << ' ' << p.memory_capacity_mb << '\n';
    }
    out << "nodes " << c.net.node_count() << '\n';
    for (LinkId i = 0; i < c.net.link_count(); ++i) {
        const auto& l = c.net.get_link(i);
        out << "link " << i << ' ' << l.from << ' ' << l.to << ' ' << l.bandwidth_bytes_per_s
            << ' ' << l.latency_s << '\n';
    }
}

void describe(Evidence& out, const Input& in, const SimulationResult& base) {
    const auto& c = in.c;
    std::vector<std::size_t> degree(c.dag.tasks().size());
    double work = 0, bytes = 0;
    std::size_t edges = 0, queued = 0, shared = 0;
    for (const auto& t : c.dag.tasks()) {
        work += t.workload_mi;
        for (const auto& e : c.dag.adjacency()[t.id]) {
            ++degree[e.to];
            ++edges;
            bytes += e.data_size_bytes;
        }
    }
    // 只有同一目标任务的不同消息竞争同一有向链路才算共享。单条消息只计一次。
    std::map<std::pair<TaskId, LinkId>, unsigned> uses;
    for (const auto& t : base.transfers) {
        for (const auto& h : t.hops) {
            ++uses[{t.destination_task_id, h.link_id}];
            queued += h.waiting_time_s > 0;
        }
    }
    for (const auto& t : base.transfers)
        shared += std::any_of(t.hops.begin(), t.hops.end(), [&](const auto& h) {
            return uses.at({t.destination_task_id, h.link_id}) > 1;
        });
    out.summary.row(c.name, in.group, in.family, in.topology, in.arrival, in.speed, in.layout,
                    in.seed, degree.size(), edges, c.ps.size(), in.degree,
                    *std::max_element(degree.begin(), degree.end()), in.target, in.actual, in.latency,
                    work, bytes, shared, queued, base.total_link_wait_time_s, base.makespan_s, in.primary);
}

using Refs = std::array<Result, Count>;
bool cut(const ScreeningRecord& r) {
    return r.action == Screening::Capacity || r.action == Screening::LowerBound;
}

void positions(Evidence& out, const step45::Case& c, const Refs& refs) {
    const auto& full = refs[Full].schedule;
    std::vector<step82::audit::Inputs> incoming(c.dag.tasks().size());
    for (const auto& t : c.dag.tasks())
        for (const auto& e : c.dag.adjacency()[t.id]) incoming[e.to].emplace_back(t.id, e.data_size_bytes);
    step82::audit::Prefix prefix(c);
    std::size_t cursor = 0;
    for (std::size_t i = 0; i < full.scheduling_order.size(); ++i) {
        const auto t = full.scheduling_order[i];
        const auto& inputs = incoming[t];
        const auto& trials = full.trials[t];
        for (std::size_t j = 0; j < trials.size(); ++j, ++cursor) {
            auto row = [&](Method m) -> const auto& { return refs[m].audit.at(cursor); };
            const auto& tight = row(Tight);
            const auto& fast = row(Fast);
            const auto& multi = row(Multi);
            const auto p = tight.processor;
            for (std::size_t m = Lower; m < Count; ++m) {
                const auto& x = refs[m].audit.at(cursor);
                check(x.task == t && x.processor == p && x.incumbent_s == tight.incumbent_s &&
                      x.lower_bound_s == tight.lower_bound_s && (m == Lower || x.checks == tight.checks),
                      "different adaptive prefix");
            }
            const auto duration = c.ps.execution_time(c.dag.tasks().at(t), p);
            const auto w = step82::audit::inspect(c, inputs, p, full, prefix, &row(Capacity));
            check(w.has_value(), "missing candidate path");
            step82::audit::verify_checks(row(Capacity), *w, duration, prefix, "capacity");
            step82::audit::verify_checks(row(Lower), *w, duration, prefix, "lower");
            step84::audit::verify_window(c, inputs, full, prefix, tight, duration, "tight");
            step84::audit::verify_window(c, inputs, full, prefix, fast, duration, "fast");
            step85::audit::same_action(row(Packed), tight);
            const bool eligible = tight.checks == 2;
            check(eligible == (multi.bin1 >= 0), "missing optional decision");
            if (eligible) step85::audit::verify_features(c, full, multi, inputs, prefix, false);
            for (auto m : {Single, Multi, Relax}) {
                const auto& a = row(m);
                const bool first = eligible && (m == Relax ?
                    ((0xfde0ffe0ef800f00ULL >> multi.bin1) & 1) : detail::net_gain(1, multi.bin1));
                const bool second = m == Multi && first && tight.action == Screening::Evaluated;
                check(a.bin1 == multi.bin1 && a.on1 == first && a.bin2 == (second ? a.bin1 : -1) &&
                      a.on2 == (second && detail::net_gain(2, a.bin1)), "incorrect gate");
                if (!eligible || first) step85::audit::same_action(a, a.on2 ? fast : tight);
                else check(a.action == Screening::Evaluated && !a.proof, "gate pruned without proof");
            }
            const auto it = std::lower_bound(trials.begin(), trials.end(), p,
                [](const auto& trial, auto id){ return trial.processor_id < id; });
            check(it != trials.end() && it->processor_id == p, "missing full position");
            out.positions.row(c.name, i, t, p, j, full.plan.processor_for_task[t], tight.incumbent_s,
                tight.lower_bound_s, it->finish_time_s, cut(row(Lower)), cut(row(Capacity)),
                cut(tight), cut(fast), cut(multi), cut(row(Relax)), multi.bin1, w->shared,
                inputs.size(), tight.action == Screening::NumericFallback);
        }
        prefix.commit(full, t);
    }
    check(cursor == full.completed_trials && prefix.transfer == full.reservations.size(),
          "incomplete audit");
}

struct Run {
    Result result;
    Ns::rep ns;
};
auto counts(const Result& r) {
    const auto& n = r.counts;
    return std::make_tuple(n.feasible,n.evaluated,n.by_lower_bound,n.by_capacity,
                           n.zero_fallback,n.numeric_fallback);
}

struct Study {
    const step45::Case& c;
    const StaticCommunicationCosts costs;
    explicit Study(const Input& in) : c(in.c), costs(c.costs()) {}

    Run run(Method m, PlanningWork* work = nullptr) const {
        const bool detail = work != nullptr;
        PlanningOptions options{detail, true, work};
        if (m == Full) {
            const auto start = Clock::now();
            auto plan = FullTcaHeftScheduler{}.schedule(c.dag, c.ps, c.net, costs, options);
            const auto end = Clock::now();
            PruningCounts n{};
            n.feasible = n.evaluated = plan.completed_trials;
            return {{std::move(plan), n, {}}, std::chrono::duration_cast<Ns>(end - start).count()};
        }
        const auto level = levels.at(m);
        const auto start = Clock::now();
        auto r = SpTcaHeftScheduler{}.schedule(c.dag, c.ps, c.net, costs, level, detail, options);
        const auto end = Clock::now();
        return {std::move(r), std::chrono::duration_cast<Ns>(end - start).count()};
    }

    void verify(const Result& ref, const Result& timed) const {
        test::identical_commits(ref.schedule, timed.schedule);
        check(counts(ref) == counts(timed) && timed.schedule.completed_trials == timed.counts.evaluated &&
              timed.audit.empty() && timed.schedule.trials.empty(), "changed trial count or output");
    }

    void audit(const Input& in, Evidence& out) const {
        Refs refs;
        const auto& full = refs[Full].schedule;
        SimulationResult base;
        for (unsigned index = 0; index < Count; ++index) {
            auto m = static_cast<Method>(index);
            PlanningWork w;
            auto& ref = refs[m];
            ref = run(m, &w).result;
            auto sim = Simulator{}.run(c.dag, c.ps, c.net, ref.schedule.plan);
            if (m == Full) {
                base = std::move(sim);
                describe(out, in, base);
            } else {
                test::verify_pruning(full, base, ref, sim);
            }
            const auto plain = run(m).result;
            verify(ref, plain);
            test::identical_replay(base, Simulator{}.run(c.dag, c.ps, c.net, plain.schedule.plan));
            const auto& n = ref.counts;
            out.work.row(c.name, names[index], n.feasible, n.evaluated, 0, n.by_lower_bound,
                         n.by_capacity,n.zero_fallback,n.numeric_fallback,w.subwindow,w.envelopes,w.windows,
                         w.calendar_queries,w.peak_bytes,w.shared,w.multiple,w.searches,w.hits,w.trial_hops,
                         w.feature_ns,w.decision_ns,w.check_ns,base.makespan_s,"ok");
        }
        test::identical_trials(refs[Tight].schedule,refs[Packed].schedule);
        test::identical_trials(refs[Single].schedule,refs[Multi].schedule);
        positions(out,c,refs);
    }

    void timing(Csv& out, unsigned process, Ns::rep tick, std::mt19937& rng) const {
        Refs refs;
        for (unsigned m = 0; m < Count; ++m) {
            refs[m] = run(static_cast<Method>(m)).result;
            test::identical_commits(refs[Full].schedule, refs[m].schedule);
        }
        auto design = pairs;
        step82::permute(design,rng);
        unsigned number = 0;
        for (const auto& [a,b] : design) {
            ++number;
            const auto order = step82::balanced_orders(rng);
            auto label = [](Method m){ return std::string(names[m]) + ".light.cache"; };
            const auto x = label(a), y = label(b);
            for (std::size_t i = 0; i <= order.size(); ++i) {
                const bool ab = i ? order[i-1] : !order[0];
                const auto first = run(ab ? a : b);
                const auto second = run(ab ? b : a);
                const auto& left = ab ? first : second;
                const auto& right = ab ? second : first;
                verify(refs[a], left.result);
                verify(refs[b], right.result);
                if (i) out.row(c.name, process, number, i, ab ? "AB" : "BA", x, y, left.ns, right.ns, 0, 0,
                               std::min(left.ns,right.ns) >= tick ? "ok" : "below_resolution");
            }
        }
    }
};

Ns::rep resolution() {
    static_assert(Clock::is_steady);
    auto tick = std::numeric_limits<Ns::rep>::max();
    auto prev = Clock::now();
    for (int i = 0; i < 100000; ++i) {
        auto now = Clock::now();
        const auto gap = std::chrono::duration_cast<Ns>(now-prev).count();
        if (gap > 0) tick = std::min(tick, gap);
        prev = now;
    }
    check(tick < std::numeric_limits<Ns::rep>::max(), "invalid clock");
    return tick;
}

void execute(const std::filesystem::path& source, const std::filesystem::path& dir,
             const std::string& mode) {
    std::filesystem::create_directories(dir);
    auto inputs = cases(source);
    check(inputs.size() == 99, "unexpected Step 8.6 input count");
    if (mode == "smoke") inputs = {inputs.front(),inputs[29],inputs.back()};
    std::string id;
    try {
        if (mode == "smoke" || mode == "audit") {
            Csv errors(dir/"rejected.csv","case,reason,target,actual");
            for (const auto& x : rejected()) errors.row(x.name,x.reason,x.target,x.actual);
            errors.file.close();
            std::ofstream manifest;
            manifest.exceptions(std::ios::failbit | std::ios::badbit);
            manifest.open(dir/"dag.txt",std::ios::binary);
            manifest << std::setprecision(std::numeric_limits<double>::max_digits10);
            Evidence out(dir);
            for (const auto& x : inputs) {
                id = x.c.name;
                serialize(manifest,x.c);
                Study(x).audit(x,out);
            }
            out.close();
            manifest.close();
            std::cout << "verified " << inputs.size() << " inputs, 9 methods each\n";
            return;
        }
        if (mode != "1" && mode != "2") throw std::invalid_argument("expected audit|smoke|1|2");
        // 两个计时进程各自重建全部输入并逐字核对。禁止只按实例名配对。
        std::ostringstream rebuilt;
        rebuilt << std::setprecision(std::numeric_limits<double>::max_digits10);
        for (const auto& x : inputs) serialize(rebuilt,x.c);
        std::ifstream original(dir/"dag.txt", std::ios::binary);
        std::ostringstream expected;
        expected << original.rdbuf();
        check(original && rebuilt.str() == expected.str(), "timed input differs from audit");
        const unsigned process = mode == "1" ? 1 : 2;
        const unsigned seed = 8606100 + process;
        std::mt19937 rng(seed);
        step82::permute(inputs, rng);
        const auto tick = resolution();
        Csv info(dir/("clock"+mode+".csv"),"process,seed,resolution_ns,clock_num,clock_den");
        info.row(mode,seed,tick,Clock::period::num,Clock::period::den);
        info.file.close();
        Csv out(dir/("timings"+mode+".csv"),
            "case,process,pair,round,order,a,b,a_ns,b_ns,a_trials,b_trials,status");
        for (const auto& x : inputs) {
            id = x.c.name;
            Study(x).timing(out, process, tick, rng);
        }
        out.file.close();
        std::cout << "timed " << inputs.size() << " inputs, process " << mode << '\n';
    } catch (const std::exception& e) {
        throw std::runtime_error(mode+" "+id+" "+e.what());
    }
}
}  // namespace step86

int main(int argc, char** argv) try {
    if (argc != 4) throw std::invalid_argument("usage: step86_experiment PUBLIC DIR smoke|audit|1|2");
    step86::execute(argv[1],argv[2],argv[3]);
    return 0;
} catch (const std::exception& e) {
    std::cerr << e.what() << '\n';
    return 1;
}
