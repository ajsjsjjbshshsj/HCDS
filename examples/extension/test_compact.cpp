#include "compact_scan.h"

#include <iostream>
#include <random>
#include <stdexcept>

namespace {
using hcds::IntervalCalendar;
using namespace hcds::detail;
using Jobs = std::vector<WindowHop>;

void check(bool ok, const char* label) {
    if (!ok) throw std::runtime_error(label);
}

bool passes_envelope(const Jobs& jobs, const IntervalCalendar& cal) {
    auto a = jobs.front().release, b = jobs.front().deadline;
    double demand = 0;
    for (const auto& h : jobs) {
        a = std::min(a, h.release);
        b = std::max(b, h.deadline);
        demand = std::nextafter(demand + h.demand, 0.0);
    }
    return demand <= cal.free_time_upper(a, b);
}

bool compare(const Jobs& jobs, const IntervalCalendar& cal, ScanWork& counters) {
    check(passes_envelope(jobs, cal), "subwindow test before envelope");
    ScanWork work;
    const auto hit = compact_scan(jobs, cal, counters);
    check(bool(hit) == bool(scan_windows(jobs, cal, ScanMode::Fast, work)), "Fast mismatch");
    check(bool(hit) == bool(scan_windows(jobs, cal, ScanMode::Exhaustive, work)), "enumeration mismatch");
    if (hit) {
        double demand = 0;
        for (const auto& h : jobs)
            if (h.release >= hit->begin && h.deadline <= hit->end)
                demand = std::nextafter(demand + h.demand, 0.0);
        check(hit->begin < hit->end && demand == hit->demand && demand > hit->available &&
              hit->available == cal.free_time_upper(hit->begin, hit->end), "uncertified rejection");
    }
    return bool(hit);
}

void controls() {
    ScanWork work;
    const Jobs overload{{1,10,1,0,0}, {7,10,2,1,0}, {7,10,2,2,0}};
    check(compare(overload, {}, work), "late overload");
    Jobs tie = overload;
    tie.back().demand = 1;
    check(!compare(tie, {}, work), "tie was removed");
    check(!compare({{1,10,2,0,0}, {1,10,3,1,0}}, {}, work) && !work.queries, "duplicate envelope");
    check(!compare({{1,10,2,0,0}, {7,10,3,1,0}}, {}, work) && !work.queries, "singleton tie");
    check(!compare({{0,10,1,0,0}, {1,9,1,1,0}, {2,8,1,2,0}}, {}, work) &&
          !work.queries && !work.peak_bytes, "common interval certificate");

    IntervalCalendar cal;
    cal.insert(2, 4);
    cal.insert(4, 6);
    check(compare({{0,10,1,0,0}, {3,5,1,1,0}}, cal, work), "nested busy singleton");
    check(!compare({{0,10,1,0,0}, {1,9,2,1,0}, {7,10,1,2,0}}, cal, work) &&
          work.queries == 1 && !work.windows, "reverse schedule did not certify free gaps");
    check(!compare({{0,10,.5,0,0}, {0,9,3,1,0}, {1,10,.5,2,0}}, cal, work) &&
          work.windows > 0, "greedy failure should only trigger a fallback");
    const Jobs ambiguous{{0,1,1,0,0}, {7,9,1.5,1,0}, {7,9,1.5,2,0}};
    check(compare(ambiguous, {}, work) && work.ambiguous, "ambiguous batch hid later overload");
    const auto big = std::ldexp(1., 52);
    check(!compare({{1,3,.25,0,0}, {big+2,big+5,3,1,0}}, {}, work), "wide-axis tie");
    check(!compare({{0,4,1,0,0}, {2,3,up(1),1,0}}, {}, work), "one-ulp tie");
    check(!compact_scan({{0,2,1,0,0}, {3,2,1,1,0}}, {}, work), "invalid hop");
    check(!compact_scan({}, cal, work) && !work.windows && !work.queries &&
          !work.peak_bytes && !work.ambiguous, "counter leakage");
}

// All pairs of unit-grid ranges and every calendar on a five-tick axis.
void pairs() {
    Jobs samples;
    for (int a = 0; a < 5; ++a)
        for (int b = a+1; b <= 5; ++b)
            for (int p = 1; p <= b-a; ++p)
                samples.push_back({double(a),double(b),double(p),0,0});
    ScanWork work;
    for (int mask = 0; mask < 32; ++mask) {
        IntervalCalendar cal;
        for (int s = 0; s < 5; ++s)
            if (mask & (1 << s)) cal.insert(s, s+1);
        for (const auto& a : samples) for (const auto& b : samples) {
            const Jobs jobs{a,b};
            if (!passes_envelope(jobs, cal)) continue;
            bool overload = false;
            for (int i = 0; i < 5; ++i) {
                int free = 0;
                for (int j = i+1; j <= 5; ++j) {
                    free += (mask & (1 << (j-1))) == 0;
                    double demand = 0;
                    for (const auto& h : jobs)
                        if (i <= h.release && j >= h.deadline) demand += h.demand;
                    overload |= demand > free;
                }
            }
            check(compare(jobs, cal, work) == overload, "integer oracle mismatch");
        }
    }
}

void random_cases() {
    std::mt19937 gen(880401);
    ScanWork work;
    int eligible = 0, hits = 0, large = 0;
    for (int i = 0; i < 6000; ++i) {
        const double shift = i % 3 == 0 ? std::ldexp(1., 52) : 0;
        const auto count = 3 + gen() % 40;
        Jobs jobs;
        for (std::size_t j = 0; j < count; ++j) {
            const auto start = gen() % 24;
            const auto end = i % 4 == 0 ? 24 : start+1+gen()%(24-start);
            double demand = (1+gen()%8) / 10.0;
            if (j % 3 == 0) demand = up(demand);
            jobs.push_back({shift+start, shift+end, demand, j, 0});
        }
        IntervalCalendar cal;
        for (int s = 0; s < 24; ++s)
            if (gen() % 6 == 0) cal.insert(shift+s, shift+s+1);
        if (!passes_envelope(jobs, cal)) continue;
        ++eligible;
        hits += compare(jobs, cal, work);
        large += count > 32;
    }
    check(eligible > 3000 && hits > 500 && hits < eligible && large > 100, "incomplete stress coverage");
    std::cout << "eligible=" << eligible << " hits=" << hits << " q>32=" << large << '\n';
}
}  // namespace

int main() try {
    controls();
    pairs();
    random_cases();
    return 0;
} catch (const std::exception& e) {
    std::cerr << e.what() << '\n';
    return 1;
}
