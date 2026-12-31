// 同一前缀的局部开关诊断，独立于正式计时。只用开发输入。
#include "pruning.h"
#include "record_csv.h"
#include "step6_cases.h"
#include "step82_audit.h"

#include <array>
#include <iostream>

namespace {
using namespace hcds;
using test::check;
using Pass = detail::PruningPass;
using Clock = std::chrono::steady_clock;
using Level = PruningLevel;
constexpr int batch = 8;

void measure(const step45::Case& c, records::Csv& out) {
    const auto full = FullTcaHeftScheduler{}.schedule(c.dag, c.ps, c.net, c.costs());
    const auto fixed = SpTcaHeftScheduler{}.schedule(c.dag, c.ps, c.net, c.costs(), Level::Fast, true);
    step82::audit::Prefix prefix(c);
    detail::PlanningRoutes routes(c.net, false);
    std::vector<std::vector<detail::Input>> inputs(c.dag.tasks().size());
    for (const auto& t : c.dag.tasks()) {
        const auto& edges = c.dag.adjacency()[t.id];
        for (std::size_t i = 0; i < edges.size(); ++i)
            inputs[edges[i].to].push_back({t.id, i, edges[i].data_size_bytes});
    }
    Pass lower(Level::NoQueue, false, c.net.link_count());
    Pass single(Level::Always, false, c.net.link_count());
    single.calibrate_envelope_only();
    Pass multi(Level::Always, false, c.net.link_count());
    const std::array<Pass*, 3> arm{&lower, &single, &multi};
    std::size_t cursor = 0;
    for (auto t : full.scheduling_order) {
        const auto& task = c.dag.tasks()[t];
        for (std::size_t j = 0; j < full.trials[t].size(); ++j) {
            const auto& row = fixed.audit.at(cursor++);
            if (row.checks != 2) continue;
            const auto p = row.processor;
            const auto& slot = prefix.slots[p];
            auto pos = Pass::prepare_one(p, c.ps.execution_time(task, p), inputs[t], c.ps,
                                         routes, full, slot, true);
            check(pos && pos->lower == row.lower_bound_s && row.incumbent_s, "bad calibration prefix");
            const auto trial = std::find_if(full.trials[t].begin(), full.trials[t].end(),
                                            [p](const auto& f) { return f.processor_id == p; });
            check(trial != full.trials[t].end(), "missing calibration trial");
            const bool hit1 = row.action == Screening::Capacity && !row.subwindow;
            const bool hit2 = row.subwindow;
            const auto bin = multi.screen(t, *pos, row.incumbent_s, c.net, slot, prefix.links).bin1;
            // 每种方法都从同一份已寻路的候选开始，路径复制在时钟外。
            // 0..2 仅筛选，3..5 包含存活候选的完整试排及其临时对象析构。
            for (int r = -1; r < 6; ++r) {
                std::array<long long, 6> elapsed{};
                for (int k = 0; k < 6; ++k) {
                    const int index = (r % 2 ? 5 - k : k);
                    const int a = index % 3;
                    std::vector<detail::BoundedPosition> copies(batch, *pos);
                    std::array<double, batch> finishes{};
                    int cuts = 0;
                    const auto start = Clock::now();
                    for (int i = 0; i < batch; ++i) {
                        auto& copy = copies[i];
                        const auto result = arm[a]->screen(t, copy, row.incumbent_s, c.net, slot, prefix.links);
                        if (result.action == Screening::Capacity) ++cuts;
                        else if (index >= 3)
                            finishes[i] = detail::probe_trial(task, inputs[t], c.ps, routes, full,
                                                              slot, prefix.links, copy);
                    }
                    elapsed[index] = std::chrono::duration_cast<std::chrono::nanoseconds>(
                        Clock::now() - start).count();
                    const bool cut = (a >= 1 && hit1) || (a == 2 && hit2);
                    check(cuts == (cut ? batch : 0), "changed check in probe");
                    for (auto f : finishes)
                        check(f == (index >= 3 && !cut ? trial->finish_time_s : 0), "changed local EFT");
                }
                if (r >= 0)
                    out.row(c.name, t, p, bin, hit1, hit2, row.action == Screening::NumericFallback,
                            r, batch, elapsed[0], elapsed[1], elapsed[2], elapsed[3], elapsed[4], elapsed[5]);
            }
        }
        prefix.commit(full, t);
    }
}
}  // namespace

int main(int argc, char** argv) try {
    if (argc != 2 || std::filesystem::exists(argv[1]))
        throw std::invalid_argument("usage: step85_calibration NEW.csv");
    records::Csv output(argv[1], "case,task,processor,bin,hit1,hit2,numeric,round,batch,c0,c1,c2,t0,t1,t2");
    for (auto seed : {6100u, 6101u})
        step6::for_seed(seed, [&](step6::Input x) {
            if (x.family != "C") measure(x.c, output);
        });
    output.file.close();
    std::cout << "measured local paths on development A/B\n";
    return 0;
} catch (const std::exception& e) {
    std::cerr << e.what() << '\n';
    return 1;
}
