#include "pruning.h"
#include "record_csv.h"
#include "step84_audit.h"
#include "step84_cases.h"
#include "step84_design.h"
#include "hcds/simulator.h"

#include <array>
#include <set>

namespace {
using namespace hcds;
using test::check;
using Level = PruningLevel;

// 这里给定旧日历和 U，不把这个前缀当作 Full 从头排出的整图。
void upstream(records::Csv& csv, double busy_until) {
    NetworkTopology net;
    for (const auto* label : {"A", "B", "C", "dst"}) net.add_node(label);
    const auto b = net.add_link(1, 0, 3, 0);
    const auto c = net.add_link(2, 0, 3, 0);
    net.add_link(0, 3, 1, 0);
    std::vector<IntervalCalendar> committed(net.link_count());
    for (auto id : {b, c}) committed[id].insert(1, busy_until);
    std::array<std::size_t, 3> sources{0, 1, 2};
    do {
        detail::BoundedPosition pos{0, 2};
        pos.lower = 7;
        auto trial = committed;
        double ready = 0;
        std::string order;
        for (auto source : sources) {
            order += "ABC"[source];
            const double bytes = source == 0 ? 1 : 3;
            auto route = net.find_route(source, 3, bytes).value();
            double release = 1;
            for (auto id : route.links) {
                const auto slot = trial[id].find_earliest(release, net.get_link(id).service_time_s(bytes));
                trial[id].insert(slot.first, slot.second);
                release = slot.second;
            }
            pos.inputs.push_back({std::move(route), 1, bytes});
            ready = std::max(ready, release);
        }
        const double eft = ready + pos.duration;
        check(eft == (busy_until == 5 ? 14 : 12), "unexpected two-hop trial");
        for (const auto m : {5u, 8u, 9u, 10u}) {
            PlanningWork work;
            detail::PruningPass pass(step84::levels[m], true, net.link_count(), &work);
            const auto row = pass.screen(3, pos, 12, net, IntervalCalendar{}, committed);
            const bool cut = busy_until == 5 && m == 10;
            check(work.delayed == (m >= 9 ? 2u : 0u) && row.subwindow == cut &&
                  (cut ? row.action == Screening::Capacity : row.action == Screening::Evaluated),
                  "release/selection ablation mismatch");
            if (cut) {
                const auto& w = row.proof.value();
                check(w.link == 2 && w.window_start_s == 6 && w.window_end_s >= 10 &&
                      w.demand_lower_s > w.available_upper_s && w.available_upper_s >= 4,
                      "wrong two-hop window");
            }
            std::string members;
            if (cut) {
                for (std::size_t i = 0; i < sources.size(); ++i) {
                    if (sources[i] == 0) continue;
                    if (!members.empty()) members += '|';
                    members += std::to_string(i) + ":1";
                }
            }
            csv.row(order, busy_until, step84::names[m], 12, eft, work.delayed, int(cut),
                    cut ? std::optional<double>(row.proof->window_start_s) : std::nullopt,
                    cut ? std::optional<double>(row.proof->window_end_s) : std::nullopt,
                    cut ? std::optional<double>(row.proof->demand_lower_s) : std::nullopt,
                    cut ? std::optional<double>(row.proof->available_upper_s) : std::nullopt,
                    cut ? std::optional<LinkId>(row.proof->link) : std::nullopt, members);
        }
    } while (std::next_permutation(sources.begin(), sources.end()));
}

void natural(records::Csv& csv, bool tie) {
    auto c = step84::local_overload(tie);
    const auto full = FullTcaHeftScheduler{}.schedule(c.dag, c.ps, c.net, c.costs());
    const auto base = Simulator{}.run(c.dag, c.ps, c.net, full.plan);
    check(full.plan.processor_for_task[c.join] == (tie ? 3u : 4u), "wrong Full winner");
    for (std::size_t m = 1; m < step84::names.size(); ++m) {
        const auto sp = SpTcaHeftScheduler{}.schedule(c.dag, c.ps, c.net, c.costs(), step84::levels[m], true);
        const auto sim = Simulator{}.run(c.dag, c.ps, c.net, sp.schedule.plan);
        test::verify_pruning(full, base, sp, sim);
        const auto& last = sp.audit.back();
        const bool cut = !tie && (m == 6 || m == 7 || m == 8 || m == 10);
        check(last.processor == 3 && last.lower_bound_s == 11 && last.incumbent_s == 12 &&
              last.subwindow == cut && (cut ? last.action == Screening::Capacity :
              last.action == Screening::Evaluated), "local screening regression");
        if (m >= 5) step84::audit_positions(csv.file, c, full, base, sp, sim, step84::names[m]);
    }
}

void design() {
    std::set<std::array<std::size_t, 4>> seen;
    for (const auto& [a, b] : step84::comparisons()) {
        check(a.detail == b.detail && a.cache == b.cache, "mixed timing settings");
        check(seen.insert({a.method, b.method, a.detail, a.cache}).second, "duplicate contrast");
    }
    check(seen.size() == 80, "incomplete design");
    for (std::size_t m = 5; m < step84::names.size(); ++m) {
        for (auto detail : {0u, 1u}) for (auto cache : {0u, 1u})
            check(seen.count({0, m, detail, cache}), "missing paired Full");
    }
}
}  // namespace

int main(int argc, char** argv) try {
    check(argc == 2, "expected an output directory");
    std::filesystem::path dir(argv[1]);
    std::filesystem::create_directories(dir);
    records::Csv local(dir / "local.csv", step84::position_header);
    records::Csv prefix(dir / "upstream.csv",
        "order,busy_until_s,method,incumbent_s,eft_s,delayed,cut,begin_s,end_s,demand_s,available_s,link,members");
    design();
    natural(local, false);
    natural(local, true);
    upstream(prefix, 5);
    upstream(prefix, 3);
    local.file.close();
    prefix.file.close();
    return 0;
} catch (const std::exception& e) {
    std::cerr << e.what() << '\n';
    return 1;
}
