#include "hcds/simulator.h"
#include "record_csv.h"
#include "step52_cases.h"
#include "verify_pruning.h"

#include <array>
#include <chrono>
#include <iostream>
#include <map>
#include <type_traits>
#include <utility>

namespace {
using namespace hcds;
using records::Csv;
using step52::Case;
using step52::Probe;
using Level = PruningLevel;
using Clock = std::chrono::steady_clock;
using Nanoseconds = std::chrono::nanoseconds;

struct Method {
    const char* name;
    Level level;
};
constexpr Method methods[] = {{"full", Level::Disabled}, {"ordered", Level::Ordered},
                              {"lower", Level::NoQueue}, {"capacity", Level::Capacity},
                              {"slot", Level::SlotDeadline}};
constexpr auto n = std::size(methods);

struct Input {
    Case c;
    std::string group;
    std::optional<unsigned> seed;
    std::array<std::size_t, n> trials{};
};

// CCR 只依赖输入。相同消息和有序处理器对复用一次寻路，不共享调度器的任何状态。
std::optional<double> ccr(const Case& c, std::size_t edges) {
    double computation = 0, communication = 0;
    const auto& tasks = c.dag.tasks();
    std::map<std::tuple<ProcessorId, ProcessorId, double>, std::optional<double>> costs;
    for (const auto& t : tasks) {
        double total = 0;
        std::size_t count = 0;
        for (ProcessorId p = 0; p < c.ps.size(); ++p) {
            if (!c.ps.is_memory_feasible(p, t.memory_demand_mb)) continue;
            total += c.ps.execution_time(t, p);
            ++count;
        }
        test::check(count > 0, "task has no feasible processor");
        computation += total / count;
        for (const auto& e : c.dag.adjacency()[t.id]) {
            if (e.data_size_bytes == 0) continue;
            double service = 0;
            std::size_t pairs = 0;
            for (ProcessorId p = 0; p < c.ps.size(); ++p) {
                if (!c.ps.is_memory_feasible(p, t.memory_demand_mb)) continue;
                for (ProcessorId q = 0; q < c.ps.size(); ++q) {
                    if (p == q || !c.ps.is_memory_feasible(q, tasks[e.to].memory_demand_mb)) continue;
                    auto [it, fresh] = costs.try_emplace(std::make_tuple(p, q, e.data_size_bytes));
                    if (fresh) {
                        const auto route = c.net.find_route(c.ps.get_processor(p).network_node_id,
                            c.ps.get_processor(q).network_node_id, e.data_size_bytes);
                        if (route) it->second = route->estimated_time_s;
                    }
                    if (it->second) {
                        service += *it->second;
                        ++pairs;
                    }
                }
            }
            if (!pairs) return std::nullopt;
            communication += service / pairs;
        }
    }
    test::check(computation > 0, "undefined mean computation");
    return edges ? (communication / edges) / (computation / tasks.size()) : 0;
}

std::size_t hop_count(const std::vector<TransferRecord>& transfers) {
    std::size_t total = 0;
    for (const auto& t : transfers) total += t.hops.size();
    return total;
}

void write_proof(Csv& csv, const Case& c, const char* mode, const ScreeningRecord& r,
                 const TcaHeftResult& full) {
    constexpr const char* names[] = {"evaluated", "zero", "numeric", "lower", "capacity", "slot"};
    const auto& all = full.trials[r.task];
    const auto ref = std::find_if(all.begin(), all.end(), [&](const auto& t) {
        return t.processor_id == r.processor;
    });
    csv.row(c.name, mode, r.task, r.processor, names[static_cast<int>(r.action)],
            r.lower_bound_s, r.incumbent_s, ref->finish_time_s,
            r.proof ? std::optional<LinkId>(r.proof->link) : std::nullopt,
            r.proof ? std::optional<double>(r.proof->latest_start_upper_s) : std::nullopt,
            r.proof ? std::optional<double>(r.proof->window_start_s) : std::nullopt,
            r.proof ? std::optional<double>(r.proof->window_end_s) : std::nullopt,
            r.proof ? std::optional<double>(r.proof->demand_lower_s) : std::nullopt,
            r.proof ? std::optional<double>(r.proof->available_upper_s) : std::nullopt);
}

void verify(Input& input, Csv& cases, Csv& counts, Csv& proofs) {
    const auto& c = input.c;
    const auto costs = c.costs();
    std::size_t edges = 0;
    for (const auto& row : c.dag.adjacency()) edges += row.size();
    const auto ratio = ccr(c, edges);
    const auto full = FullTcaHeftScheduler{}.schedule(c.dag, c.ps, c.net, costs);
    const auto base = Simulator{}.run(c.dag, c.ps, c.net, full.plan);
    cases.row(c.name, input.group, input.seed, c.dag.tasks().size(), edges, c.ps.size(),
              c.net.link_count(), ratio, ratio ? "ok" : "no_pair", full.predicted_makespan,
              base.makespan_s, full.reservations.size(), hop_count(full.reservations),
              hop_count(base.transfers));
    input.trials[0] = test::trial_count(full);
    counts.row(c.name, methods[0].name, input.trials[0], input.trials[0], 0, 0, 0, 0, 0, "");
    for (std::size_t m = 1; m < n; ++m) {
        const auto [name, level] = methods[m];
        try {
            const auto sp = SpTcaHeftScheduler{}.schedule(c.dag, c.ps, c.net, costs, level, true);
            const auto sim = Simulator{}.run(c.dag, c.ps, c.net, sp.schedule.plan);
            const auto loss = test::verify_pruning(full, base, sp, sim);
            if (level == Level::Ordered) test::identical(full, base, sp.schedule, sim);
            const auto& a = sp.counts;
            input.trials[m] = a.evaluated;
            counts.row(c.name, name, a.feasible, a.evaluated, a.by_lower_bound, a.by_capacity,
                       a.by_slot, a.zero_fallback, a.numeric_fallback, loss);
            if (input.group == "probe") {
                for (const auto& row : sp.audit) {
                    if (row.task == c.join) write_proof(proofs, c, name, row, full);
                }
            }
        } catch (const std::exception& e) {
            throw std::runtime_error(c.name + "/" + name + ": " + e.what());
        }
    }
}

void measure(const Input& input, std::size_t offset, Csv& csv) {
    const auto& c = input.c;
    const auto costs = c.costs();
    std::array<std::array<Nanoseconds::rep, 5>, n> elapsed{};
    // 五轮循环移位，每个策略在每个顺位恰好出现一次。关闭审计，计时止于返回。
    for (std::size_t round = 0; round < elapsed[0].size(); ++round) {
        for (std::size_t col = 0; col < n; ++col) {
            const auto m = (offset + round + col) % n;
            const auto level = methods[m].level;
            const auto timed = [&](auto schedule) {
                const auto begin = Clock::now();
                const auto result = schedule();
                const auto end = Clock::now();
                elapsed[m][round] = std::chrono::duration_cast<Nanoseconds>(end - begin).count();
                if constexpr (std::is_same_v<std::decay_t<decltype(result)>, TcaHeftResult>) {
                    return test::trial_count(result);
                } else {
                    return test::trial_count(result.schedule);
                }
            };
            const auto count = level == Level::Disabled
                ? timed([&] { return FullTcaHeftScheduler{}.schedule(c.dag, c.ps, c.net, costs); })
                : timed([&] { return SpTcaHeftScheduler{}.schedule(c.dag, c.ps, c.net, costs, level); });
            test::check(count == input.trials[m], "trial count changed in timed run");
        }
    }
    for (std::size_t m = 0; m < n; ++m) {
        const auto& t = elapsed[m];
        auto sorted = t;
        std::sort(sorted.begin(), sorted.end());
        csv.row(c.name, methods[m].name, t[0], t[1], t[2], t[3], t[4], sorted[2]);
    }
}
}  // namespace

int main(int argc, char** argv) try {
    if (argc < 2 || argc > 3 || (argc == 3 && std::string(argv[2]) != "--verify-only")) {
        throw std::invalid_argument("usage: step52_ablation OUTPUT_DIR [--verify-only]");
    }
    std::vector<Input> inputs;
    step51::for_each_case([&](Case c) { inputs.push_back({std::move(c), "legacy", std::nullopt}); });
    for (auto kind : {Probe::Capacity, Probe::MultiHop, Probe::Gap, Probe::Tie}) {
        inputs.push_back({step52::probe(kind), "probe", std::nullopt});
    }
    step52::generated([&](Case c, unsigned seed) {
        inputs.push_back({std::move(c), "layered", seed});
    });
    const std::filesystem::path dir(argv[1]);
    std::filesystem::create_directories(dir);
    Csv cases(dir / "cases.csv",
        "case,group,seed,tasks,edges,processors,links,ccr,ccr_status,predicted_s,makespan_s,transfers,plan_hops,replay_hops");
    Csv counts(dir / "counts.csv", "case,mode,feasible,trials,lower,capacity,slot,zero,numeric,min_loss_s");
    Csv proofs(dir / "proofs.csv",
        "case,mode,task,processor,action,L_s,U_s,full_eft_s,link,deadline_s,begin_s,end_s,demand_lower_s,free_upper_s");
    for (auto& input : inputs) verify(input, cases, counts, proofs);
    cases.file.close();
    counts.file.close();
    proofs.file.close();
    std::cout << "verified " << inputs.size() << " cases x " << n - 1 << " variants vs Full\n";
    if (argc == 3) return 0;
    Csv timings(dir / "timings.csv", "case,mode,t1_ns,t2_ns,t3_ns,t4_ns,t5_ns,median_ns");
    for (std::size_t i = 0; i < inputs.size(); ++i) measure(inputs[i], i, timings);
    timings.file.close();
    std::cout << "timed " << inputs.size() * n * 5 << " schedules\n";
    return 0;
} catch (const std::exception& e) {
    std::cerr << e.what() << '\n';
    return 1;
}
