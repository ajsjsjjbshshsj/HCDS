#include "verify_pruning.h"
#include "hcds/interval_calendar.h"
#include "hcds/simulator.h"
#include "hcds/sp_tca_heft_scheduler.h"
#include "step52_cases.h"

namespace {
using namespace hcds;
using namespace test;

void strict_bound() {
    auto c = step45::competition(true, 3, 24);
    const auto full = FullTcaHeftScheduler{}.schedule(c.dag, c.ps, c.net, c.costs());
    const auto sp = SpTcaHeftScheduler{}.schedule(c.dag, c.ps, c.net, c.costs());
    const auto& reduced = sp.schedule;
    check(full.trials[4].size() == 3 && reduced.trials[4].size() < full.trials[4].size(),
          "a strictly slower X candidate must be pruned");
}

using Level = PruningLevel;
using step45::Case;
using step52::Probe;

SpTcaHeftResult compare(const Case& c, Level level) {
    const auto costs = c.costs();
    const auto full = FullTcaHeftScheduler{}.schedule(c.dag, c.ps, c.net, costs);
    const auto sp = SpTcaHeftScheduler{}.schedule(c.dag, c.ps, c.net, costs, level, true);
    const auto base = Simulator{}.run(c.dag, c.ps, c.net, full.plan);
    const auto sim = Simulator{}.run(c.dag, c.ps, c.net, sp.schedule.plan);
    if (level == Level::Disabled) {
        identical(full, base, sp.schedule, sim);
        check(sp.audit.empty() && sp.counts.evaluated == trial_count(full), "disabled");
    } else {
        verify_pruning(full, base, sp, sim);
        if (level == Level::Ordered) identical(full, base, sp.schedule, sim);
    }
    return sp;
}

const ScreeningRecord& record(const SpTcaHeftResult& sp, TaskId t, ProcessorId p) {
    for (const auto& r : sp.audit) {
        if (r.task == t && r.processor == p) return r;
    }
    throw std::runtime_error("missing screening record");
}

void nested_bounds() {
    for (const auto which : {Probe::Capacity, Probe::MultiHop}) {
        const auto c = step52::probe(which);
        const auto basic = compare(c, Level::NoQueue);
        const auto capacity = compare(c, Level::Capacity);
        check(record(basic, c.join, 5).action == Screening::Evaluated, "L cannot exclude equal EFT");
        const auto& row = record(capacity, c.join, 5);
        check(row.action == Screening::Capacity && row.lower_bound_s == 6 &&
              row.incumbent_s == (which == Probe::MultiHop ? 7 : 6) && row.proof &&
              row.proof->window_start_s == (which == Probe::MultiHop ? 2.75 : 2) &&
              row.proof->demand_lower_s > row.proof->available_upper_s,
              "missed shared link capacity");
        if (which == Probe::MultiHop) {
            check(row.proof->window_end_s >= 4.5 && row.proof->window_end_s < 5 &&
                  row.proof->link == 7, "downstream service ignored");
        }
    }
    const auto gap = step52::probe(Probe::Gap);
    const auto loose = compare(gap, Level::Capacity);
    const auto tight = compare(gap, Level::SlotDeadline);
    const auto& w = record(tight, gap.join, 5);
    check(loose.schedule.start_times[5] == 7 && loose.schedule.finish_times[5] == 10 &&
          record(loose, gap.join, 5).action == Screening::Evaluated,
          "loose deadline must allow equal capacity");
    check(w.action == Screening::SlotDeadline && w.lower_bound_s == 6 && w.incumbent_s == 10 && w.proof &&
          w.proof->latest_start_upper_s >= 5 && w.proof->latest_start_upper_s < 6 &&
          tight.schedule.trials[gap.join].size() == 1, "missing calendar deadline");
    const auto tie = step52::probe(Probe::Tie);
    const auto sp = compare(tie, Level::SlotDeadline);
    check(record(sp, tie.join, 5).lower_bound_s == 6 &&
          record(sp, tie.join, 4).incumbent_s == 10 &&
          sp.schedule.plan.processor_for_task[tie.join] == 4 &&
          sp.schedule.trials[tie.join].size() == 2, "smaller ID visited later must win a tie");
}

void calendars() {
    IntervalCalendar slots, link;
    slots.insert(7, 10);
    link.insert(2, 3);
    const auto cutoff = slots.latest_start_upper(10, 2);
    check(cutoff && *cutoff >= 5 && *cutoff < 6 && link.free_time_upper(1, *cutoff) < 4 &&
          link.free_time_upper(1, 8) >= 4, "hand calculation");
    link.insert(4, 8);
    check(link.free_time_upper(5, 7) == 0 && link.free_time_upper(2, 3) == 0 &&
          link.free_time_upper(2.5, 6) >= 1 && link.free_time_upper(2.5, 6) < 2 &&
          link.free_time_upper(4, 4) == 0, "clipped intervals");
    rejects<std::invalid_argument>([&] { slots.latest_start_upper(1, 0); }, "zero duration");
    rejects<std::invalid_argument>([&] { slots.free_time_upper(2, 1); }, "negative window");
    rejects<std::invalid_argument>([&] { slots.latest_start_upper(inf, 1); }, "invalid deadline");
    check(slots.find_earliest(6, 2).first == 10, "query changed the calendar");

    // 穷举八个单位区间的所有占用组合，逐格枚举作为独立参照。
    for (int mask = 0; mask < 256; ++mask) {
        IntervalCalendar cal;
        for (int k = 0; k < 8; ++k) {
            if ((mask >> k) & 1) cal.insert(k, k + 1);
        }
        for (int end = 0; end <= 10; ++end) {
            for (int start = 0; start <= end; ++start) {
                int free = 0;
                for (int j = start; j < end; ++j) free += 1 - ((mask >> j) & 1);
                auto cap = cal.free_time_upper(start, end);
                check(cap >= free && cap < free + 1, "calendar capacity underestimated");
            }
            for (int duration = 1; duration < 5; ++duration) {
                int last = -1;
                for (int s = 0; s + duration <= end; ++s) {
                    if (((mask >> s) & ((1 << duration) - 1)) == 0) last = s;
                }
                const auto upper = cal.latest_start_upper(end, duration);
                check(last < 0 ? !upper : (upper && *upper >= last && *upper < last + 1),
                      "latest slot bound vs exhaustive start times");
            }
        }
    }
}

void numeric_cases() {
    Case c;
    c.net.add_node("single");
    c.ps.add_processor(1, 1, 0);
    c.ps.add_processor(std::nextafter(1.0, 0.0), 1, 0);
    c.dag.add_task(1, 1);
    c.dag.add_task(0, 1);
    c.dag.add_dependency(0, 1, 0);
    const auto near = compare(c, Level::SlotDeadline);
    check(record(near, 0, 1).action == Screening::NumericFallback &&
          near.counts.zero_fallback == 2, "adjacent EFT or zero task");

    Case huge;
    huge.ps.add_processor(2, 1, 0);
    huge.ps.add_processor(1, 1, 1);
    huge.net.add_node("source");
    huge.net.add_node("dest");
    huge.net.add_link(0, 1, 1, 0);
    huge.dag.add_task(2e20, 1);
    huge.dag.add_task(0, 1);
    huge.dag.add_dependency(0, 1, 1);
    rejects<std::overflow_error>([&] {
        SpTcaHeftScheduler{}.schedule(huge.dag, huge.ps, huge.net, huge.costs());
    }, "pruning must not hide lost clock precision");

    Case z;
    z.ps.add_processor(10, 1, 0);
    z.ps.add_processor(1, 2, 1);
    z.net.add_node("a");
    z.net.add_node("b");
    z.net.add_link(0, 1, std::numeric_limits<double>::max(), 0);
    z.dag.add_task(10, 1);
    z.dag.add_task(1, 2);
    z.dag.add_dependency(0, 1, std::numeric_limits<double>::min());
    const auto instant = compare(z, Level::SlotDeadline);
    check(record(instant, 1, 1).action == Screening::ZeroFallback &&
          instant.schedule.reservations[0].hops[0].finish_time_s == 1, "zero service");
    z.net = {};
    z.net.add_node("a");
    z.net.add_node("b");
    rejects<std::domain_error>([&] {
        SpTcaHeftScheduler{}.schedule(z.dag, z.ps, z.net, z.costs());
    }, "all routes unreachable");
}

void mixed_graphs() {
    // 并行边、共享端点、非整数服务、零字节与零工作量，连续提交后重新检验每个位置。
    for (unsigned seed = 5300; seed < 5556; ++seed) {
        std::mt19937 rng(seed);
        Case c;
        const int n = 2 + rng() % 5;
        const auto hub = c.net.add_node("hub");
        for (int p = 0; p < n; ++p) {
            const auto ep = c.net.add_node("e" + std::to_string(p));
            c.ps.add_processor(1 + rng() % 11, 1 + p, ep);
            c.net.add_link(ep, hub, 1 + rng() % 7, 0.1);
            c.net.add_link(hub, ep, 1 + rng() % 7, 0.3);
            c.net.add_link(hub, ep, 3, 0.2);
        }
        if (seed % 2 == 0) c.ps.add_processor(3.5, 2, 1);
        for (TaskId i = 0; i < 15; ++i) {
            const auto work = rng() % 25;
            c.dag.add_task(work, 1 + rng() % n);
            for (TaskId j = 0; j < i; ++j) {
                if (rng() % 3 == 0) c.dag.add_dependency(j, i, rng() % 14);
            }
        }
        for (auto level : {Level::Disabled, Level::Ordered, Level::NoQueue,
                           Level::Capacity, Level::SlotDeadline}) {
            compare(c, level);
        }
    }
}

void unreachable_and_audit() {
    Case c;
    c.net.add_node("local");
    c.net.add_node("isolated");
    c.ps.add_processor(2, 1, 0);
    c.ps.add_processor(1, 1, 1);
    c.dag.add_task(3, 1);
    c.dag.add_task(1, 1);
    c.dag.add_dependency(0, 1, 4);
    const auto sp = compare(c, Level::SlotDeadline);
    check(sp.counts.feasible == 3 && sp.schedule.trials[1].size() == 1, "unreachable counted");

    c = step52::probe(Probe::Gap);
    const auto full = FullTcaHeftScheduler{}.schedule(c.dag, c.ps, c.net, c.costs());
    const auto base = Simulator{}.run(c.dag, c.ps, c.net, full.plan);
    auto bad = compare(c, Level::SlotDeadline);
    bad.audit.back().incumbent_s = 0;
    rejects<std::runtime_error>([&] { verify_pruning(full, base, bad, base); }, "missed wrong U");
    bad = compare(c, Level::SlotDeadline);
    bad.schedule.reservations.at(0).hops.at(0).finish_time_s += 1;
    rejects<std::runtime_error>([&] { verify_pruning(full, base, bad, base); }, "missed changed hop");
}
}  // namespace

int main() try {
    strict_bound();
    calendars();
    nested_bounds();
    numeric_cases();
    mixed_graphs();
    unreachable_and_audit();
    return 0;
} catch (const std::exception& e) {
    std::cerr << e.what() << '\n';
    return 1;
}
