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

// An output of 3 fits on either device. A waiting root needs 7 and
// has exactly one option. Both fit now if and only if we use GPU 2 first.
void unique_card() {
    Problem p = single_card(2);
    p.num_gpus = 2;
    p.capacity = {0, 8, 4};
    p.total_capacity = 12;
    append(p, {2, 1}, {{1, 2, 3}});
    append(p, {6, 1}, {{1, 2, 7}});
    Engine sim(p);
    sim.ingest(1);
    sim.ingest(2);
    sim.rule.device = 2;
    const auto &a = p.requests[1].kernels[1];
    require(sim.pick(a, 0) == 1, "control prefers GPU 1");
    Search trial(sim);
    trial.probe(sim.rule, Unlimited);
    require(trial.optimum > 18, "expected contention in the default trial");
    trial.fragmentation(Unlimited, 10);
    require(trial.optimum == 18 && trial.valid(trial.best, 18), "FGD failed to rescue both roots");
    sim.fgd.mask = Fgd::Protect;
    sim.protect(sim.pool[1], 1);
    require(sim.fgd.size == 1 && sim.pick(a, 0) == 2, "last feasible card lost");
    require(sim.pick(a, 2) == 1, "avoidance cannot forbid a legal fallback");
    require(!sim.fgd.blocks(1, 1, 7) && sim.fgd.blocks(1, 0, 7), "slot and byte boundaries");
    Plan out;
    sim.adopt(sim.rule);
    require(sim.dispatch(out, Unlimited) && out.size() == 2 && out.front().gpu == 2,
            "both roots must start on the same step");
    require(sim.used[1] == 7 && sim.used[2] == 3, "real memory charges");
}

// Six resident units and three new ones fit on GPU 1. The same inputs
// must be copied to GPU 2, which has only eight available units.
void resident_and_forecast() {
    Problem p = single_card(1);
    p.num_gpus = 2;
    p.capacity = {0, 10, 8};
    p.total_capacity = 18;
    append(p, {1, 2, 1}, {{1, 2, 6}, {2, 3, 3}});
    Engine s(p);
    s.ingest(1);
    s.rule.device = 2;
    Plan out;
    require(s.dispatch(out, Unlimited), "root");
    require(out.size() == 1 && out[0].gpu == 1, "test needs the input on GPU 1");
    s.advance(2);
    s.protect(s.pool[0], 2);
    require(s.fgd.size == 1 && s.fgd.guard[0].gpu == 1 && s.fgd.guard[0].extra == 3,
            "count only nonresident inputs");
    require(s.dispatch(out, Unlimited) && s.used[1] == 9, "allocate before release");
    require(s.forecast(1, 3) > 0 && s.forecast(1, 2) == 0 && s.forecast(2, 3) == 0,
            "credit the correct device only while work overlaps");
    s.awaiting[2] = 2;
    s.used[2] = 2;
    s.copyWake = s.now + 1;
    require(s.forecast(2, 4) > 0 && s.forecast(1, 4) == 0 && s.used[2] == 2,
            "copy prediction must not release actual memory");
    s.advance(3);
    require(s.used[2] == 0 && s.used[1] == 9, "copy available next step");
    s.advance(4);
    require(s.used[1] == 3, "input available after completion");
}

void ranking() {
    Problem p = single_card(2);
    append(p, {10, 1, 3}, {{1, 2, 2}, {1, 3, 2}});
    append(p, {1, 1}, {{1, 2, 1}});
    Engine sim(p);
    sim.ingest(1);
    sim.ingest(2);
    sim.fgd.strength = 1;
    auto &j = sim.pool[0];
    j.cells[1].gpu = 1;
    j.remaining = 4;
    const double ordinary = sim.key(j);
    sim.fgd.mask = Fgd::Close;
    require(sim.key(j) < ordinary, "exposed tail must get a discount");
    j.last = sim.now + 4;
    require(sim.key(j) == ordinary, "running sibling hides tail");
    const double shortRank = sim.nodeRank(j, 2), longRank = sim.nodeRank(j, 3);
    sim.fgd.mask = Fgd::Release;
    require(sim.nodeRank(j, 2) - shortRank > sim.nodeRank(j, 3) - longRank,
            "same net release should favor the faster node");
    sim.fgd.mask = Fgd::Balance;
    sim.occupied = 3;
    sim.delay = 4;
    const Key root{10., 1, 0}, open{10., 0, 0};
    require(!sim.startRoot(root, open), "favor completion under pressure");
    sim.now = 8;
    require(sim.startRoot(root, open), "aging root must regain priority");
}

void budget_and_prefix() {
    Problem p = single_card(3);
    for (int i = 0; i < 3; ++i) append(p, {2, 3, 1}, {{1, 2, 1}, {2, 3, 1}});
    Engine live(p);
    live.ingest(1);
    Plan fixed;
    require(live.dispatch(fixed, Unlimited) && fixed.size() == 1, "fix an online root");
    live.advance(2);
    live.ingest(2);
    live.ingest(3);
    Search s(live);
    s.fragmentation(Unlimited, 9);
    require(s.best.empty(), "trial before fallback");
    s.probe(Policy(), Unlimited);
    auto old = s.best;
    Cost limit = s.optimum;
    s.fragmentation(0, 9);
    s.rescue(fixed, 0., 9);
    require(s.optimum == limit && same(s.best, old), "expired budget changed plan");
    s.fragmentation(Unlimited, 9);
    require(s.optimum <= limit && s.valid(s.best, s.optimum), "invalid suffix");
    require(s.optimum < limit || same(s.best, old), "replaced on tie");
    require(!live.fgd.mask && live.pool[0].cells[1].gpu == 1 && live.count == 8 &&
            live.used[1] == 1 && live.busy == 1, "mutated fixed state");
}

void gate_conditions() {
    Fgd f;
    f.four = 1;
    require(f.forecastActive(2, 8, .85, false), "two devices still compete for memory");
    require(!f.forecastActive(4, 8, .82, false), "wide devices start without prediction");
    require(!f.forecastActive(1, 1, 1., false), "single device has no placement choice");
    require(!f.forecastActive(4, 2, .01, false) && f.forecastActive(4, 2, .16, false),
            "forecast pressure boundary");
    require(f.forecastActive(4, 8, .01, true), "asymmetric devices");
    f.four = 0;
    require(!f.forecastActive(2, 2, .8, true), "disabled P4");
    f.four = 2;
    require(f.forecastActive(4, 8, .01, false), "FGD P4");

    Problem p = single_card(2);
    append(p, {10, 1}, {{1, 2, 1}});
    append(p, {1, 1}, {{1, 2, 1}});
    Engine sim(p);
    sim.ingest(1);
    sim.ingest(2);
    sim.fgd.five = 1;
    sim.fgd.strength = 1;
    sim.pool[0].remaining = 1;
    sim.occupied = 3;
    sim.delay = 6;
    Key root{9., 1, 0}, open{10., 0, 0};
    require(!sim.startRoot(root, open), "exposed tail and slack");
    sim.delay = 1;
    require(sim.startRoot(root, open), "no extra wait at the boundary");
    sim.pool[0].remaining = 11;
    sim.now = 4;
    require(sim.startRoot(Key{11., 1, 0}, open), "late root must regain priority");
}

void serial_tail() {
    // A first, B second: D=33, C=23, F=11. B's shorter root can run
    // first, then A's root, A's tail and B's tail: D=34, C=23, F=2.
    const Plan ordinary{{1, 1, 1, 1}, {1, 2, 4, 1}, {2, 1, 11, 1}, {2, 2, 12, 1}};
    const Plan split{{2, 1, 1, 1}, {1, 1, 2, 1}, {1, 2, 5, 1}, {2, 2, 12, 1}};
    for (int cap : {1, 2}) {
        Problem p = single_card(2);
        p.concurrency = 1;
        p.capacity[1] = p.total_capacity = cap;
        append(p, {3, 7}, {{1, 2, 1}});
        append(p, {1, 12}, {{1, 2, 1}});
        Engine live(p);
        live.ingest(1);
        live.ingest(2);
        Search study(live);
        study.best = ordinary;
        study.optimum = 67;
        require(study.valid(ordinary, 67), "invalid serial control");
        study.serialTail(0.);
        require(study.optimum == 67 && same(study.best, ordinary), "expired serial budget");
        study.serialTail(Unlimited);
        require(study.valid(study.best, study.optimum), "serial validation");
        if (cap == 1)
            require(study.optimum == 67 && same(study.best, ordinary), "overlapping roots exceed capacity");
        else
            require(study.optimum == 59 && same(study.best, split), "shorter root must start first");
        require(live.count == 4 && live.waiting == 2 && live.used[1] == 0, "serial trial changed base");
    }
}
} // namespace

int main() {
    gate_conditions();
    serial_tail();
    unique_card();
    resident_and_forecast();
    ranking();
    deadlock_is_private();
    budget_and_prefix();
}
