// Exercise the single translation unit that goes into the submission ZIP.
#define main hw40_submission_entry
#include "Solution.cpp"
#undef main

#include <stdexcept>

namespace {
using namespace hw40;

void require(bool ok, const char *message) {
    if (!ok) throw std::runtime_error(message);
}

Problem single_card(int n) {
    Problem p;
    p.count = n;
    p.num_gpus = 1;
    p.concurrency = 2;
    p.capacity = {0, 4};
    p.total_capacity = 4;
    p.requests.reserve(n + 1);
    return p;
}

void append(Problem &p, std::vector<int> durations, std::vector<std::tuple<int, int, int>> edges) {
    auto &r = p.requests.emplace_back();
    r.kernels.resize(durations.size() + 1);
    for (int d : durations) {
        p.total_duration += d;
        ++p.kernel_count;
    }
    for (int i = 0; i < int(durations.size()); ++i) r.kernels[i + 1].duration = durations[i];
    for (auto [u, v, size] : edges) {
        r.kernels[u].outputs.push_back({v, size});
        r.kernels[v].inputs.push_back({u, size});
        r.kernels[u].output_size += size;
        r.kernels[v].input_size += size;
        ++r.kernels[v].indegree;
        r.tensor_sum += size;
    }
    preprocess_request(r, p);
}

bool same(const Plan &a, const Plan &b) {
    return a.size() == b.size() && std::equal(a.begin(), a.end(), b.begin(), [](Launch x, Launch y) {
        return std::tie(x.id, x.node, x.start, x.gpu) == std::tie(y.id, y.node, y.start, y.gpu);
    });
}

void sustained_pressure() {
    auto p = single_card(180);
    p.capacity[1] = p.total_capacity = 6;
    for (int i = 0; i < 4; ++i)
        append(p, {1, 2, 1, 1}, {{1, 2, 1}, {1, 3, 1}, {2, 4, 1}, {3, 4, 1}});
    Controller c(p);
    for (int i = 1; i <= 4; ++i) c.state.ingest(i);
    c.state.rule.cap = 10;
    Plan prefix;
    require(c.state.dispatch(prefix, Unlimited) && prefix.size() == 2, "saturate two lanes");
    require(!c.shouldPack() && !c.shouldPack() && c.shouldPack(), "wait for persistent pressure");
    c.packing = true;
    c.state.waiting = 1;
    require(c.shouldPack(), "keep packing at the low watermark");
    c.state.waiting = 0;
    require(!c.shouldPack() && !c.pressureStreak, "leave when queue drains");
    c.state.waiting = 2;
    Search online(c.state);
    online.tune(0., 1);
    require(online.flowFirst && online.lower == online.flowBound, "online lower bound");
    Search finalRound(c.state);
    require(!finalRound.flowFirst, "exact objective restored for the final round");
}

void deadlock_is_private() {
    auto p = single_card(2);
    for (int i = 0; i < 2; ++i) append(p, {1, 1, 1}, {{1, 2, 2}, {2, 3, 2}});
    Engine live(p);
    live.ingest(1);
    live.ingest(2);
    Policy pol;
    pol.cap = 3.;
    Search s(live);
    s.trySuffix(Unlimited, 16);
    require(s.best.empty() && s.optimum == INT64_MAX, "speculation needs a fallback");
    s.probe(pol, Unlimited);
    require(s.valid(s.best, s.optimum) && s.optimum == 16, "certified fallback");

    // Both roots fit. Together they leave neither chain room for its second edge.
    Engine trial = live;
    trial.speculative = true;
    trial.adopt(pol);
    Plan partial;
    require(!trial.simulate(partial, Unlimited), "deadlock must reject the trial");
    require(partial.size() == 2 && trial.count == 4 && trial.used[1] == 4 && !trial.busy,
            "expected two stranded roots");
    require(!s.valid(partial, trial.value()), "partial plan passed replay");

    const Plan safe = s.best;
    s.trySuffix(Unlimited, 16);
    require(s.optimum == 16 && same(s.best, safe), "failed or equal trials replaced fallback");
    require(!live.speculative && live.count == 6 && live.used[1] == 0 && live.drain.empty(),
            "trial mutated the live engine");
    Plan replay;
    live.adopt(pol);
    require(live.simulate(replay, Unlimited) && same(replay, safe), "fallback no longer reproducible");
}

void prefix_and_trace() {
    auto p = single_card(1);
    append(p, {1, 2, 8, 1}, {{1, 2, 1}, {1, 3, 1}, {2, 4, 1}, {3, 4, 1}});
    Engine live(p);
    live.ingest(1);
    Plan prefix;
    require(live.dispatch(prefix, Unlimited) && prefix.size() == 1, "issue the root");
    live.advance(2);
    Search s(live);
    // Deliberately serialize two independent branches of the diamond.
    const Plan serial = {{1, 2, 2, 1}, {1, 3, 4, 1}, {1, 4, 12, 1}};
    s.best = serial;
    s.optimum = 25;
    require(s.valid(serial, 25) && !s.valid(serial, 24), "incorrect objective replay");
    auto bad = serial;
    bad.front() = prefix.front();
    require(!s.valid(bad, 25), "cannot resubmit the fixed root");
    bad.front().start = 2;
    require(!s.valid(bad, 25), "cannot move the fixed root");
    bad = serial;
    bad.back().start = 11;
    require(!s.valid(bad, 23), "join started before last input");

    s.trySuffix(0., 10);
    require(s.optimum == 25 && same(s.best, serial), "expired budget replaced the incumbent");
    Engine trial = live;
    Policy pol;
    s.traceGuide(trial, pol, 0);
    const auto &cells = trial.pool[0].cells;
    require(pol.guided && cells[3].target < 4 && cells[4].target < 12 && cells[2].target == 2,
            "trace must prioritize the last input and join");
    require(cells[1].target == 0 && live.pool[0].cells[3].target == 0, "guide escaped the trial");

    s.trySuffix(Unlimited, 10);
    require(s.optimum == 21 && s.valid(s.best, 21), "parallel suffix did not improve V");
    require(live.now == 2 && live.count == 3 && live.used[1] == 2 && live.pool[0].cells[1].gpu == 1,
            "replay changed the fixed prefix");
}
} // namespace

int main() {
    sustained_pressure();
    deadlock_is_private();
    prefix_and_trace();
    return 0;
}
