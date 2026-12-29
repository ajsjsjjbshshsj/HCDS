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

void budget_guard() {
    auto expired = Search::tailBudget(.575, .565, .001);
    auto tiny = Search::tailBudget(.541, .565, .001);
    require(!expired.rounds && !tiny.rounds, "skip a spent or too small budget");
    auto brief = Search::tailBudget(.505, .565, .001);
    require(brief.rounds == 1 && std::abs(brief.raceEnd - .532) < 1e-9 &&
            std::abs(brief.sweepEnd - .550) < 1e-9, "brief budget");
    auto slow = Search::tailBudget(.505, .565, .025);
    require(slow.raceEnd == .505 && slow.rounds == 1, "slow trials yield to backfill");
    auto large = Search::tailBudget(.150, .565, .001);
    require(large.rounds == 24 && std::abs(large.raceEnd - .410) < 1e-9 &&
            std::abs(large.sweepEnd - .550) < 1e-9, "normal budget");
}

void protect_prefix() {
    auto p = single_card(3);
    append(p, {1, 5, 1}, {{1, 2, 1}, {1, 3, 1}});
    append(p, {1, 1}, {{1, 2, 1}});
    Engine live(p);
    live.ingest(1);
    live.ingest(2);
    Plan prefix;
    require(live.dispatch(prefix, Unlimited) && prefix.size() == 2, "submit two roots");
    live.advance(2);
    Search s(live);
    s.best = {{1, 2, 2, 1}, {1, 3, 2, 1}, {2, 2, 3, 1}};
    s.optimum = 16;
    const auto serial = s.best;
    s.refineTail(prefix, Unlimited, 10);
    require(same(s.best, serial) && s.optimum == 16, "no postprocessing before final batch");
    p.count = 2;
    require(s.valid(serial, 16), "suffix fixture");
    s.refineTail(prefix, 0., 10);
    require(same(s.best, serial) && s.optimum == 16, "no spare time");
    s.refineTail(prefix, Unlimited, 10);
    require(s.optimum == 15 && s.valid(s.best, 15), "suffix recovery after fixed roots");
    require(live.count == 3 && live.now == 2 && live.occupied == 3, "no mutation of live state");
    for (const auto &x : s.best)
        require(x.node != 1 && x.start >= 2, "kept committed prefix");
    const auto optimum = s.best;
    s.refineTail(prefix, Unlimited, 10);
    require(same(s.best, optimum), "ties leave the incumbent intact");
}
void release_slack() {
    auto p = single_card(2);
    append(p, {1, 5, 1}, {{1, 2, 1}, {1, 3, 1}});
    append(p, {1, 1}, {{1, 2, 1}});
    Engine live(p);
    live.ingest(1);
    live.ingest(2);
    Search check(live);
    // Both slots are occupied at tick 2. The short sibling can wait until
    // tick 6, allowing job 2 to finish one tick earlier.
    Plan plan = {{1, 1, 1, 1}, {2, 1, 1, 1}, {1, 2, 2, 1}, {1, 3, 2, 1}, {2, 2, 3, 1}};
    const Plan initial = plan;
    Cost score = 16;
    require(check.valid(plan, score), "initial slack schedule");
    SuffixRepair(p, 1, plan, score, 0.).sweep({}, 24);
    require(same(plan, initial) && score == 16, "no changes on expiry");
    SuffixRepair(p, 1, plan, score, Unlimited).sweep({}, 24);
    require(score == 15 && check.valid(plan, score), "one tick of slack recovered");
}

void independent_trials() {
    auto p = single_card(2);
    p.concurrency = 1;
    p.num_gpus = 2;
    p.capacity = {0, 4, 4};
    p.total_capacity = 8;
    append(p, {3, 1}, {{1, 2, 1}});
    append(p, {1, 1}, {{1, 2, 1}});
    Engine live(p);
    live.ingest(1);
    live.ingest(2);
    Search search(live);
    search.best = {{1, 1, 1, 1}, {1, 2, 4, 1}, {2, 1, 5, 2}, {2, 2, 6, 2}};
    search.optimum = 21;
    require(search.valid(search.best, 21), "serial fixture");
    search.race({}, 0., 10, false);
    require(search.optimum == 21 && search.trials == 0, "expired race");
    search.race({}, Unlimited, 10, false);
    require(search.optimum == 11 && search.valid(search.best, 11), "parallel schedule");
    require(live.count == 4 && !live.busy && live.waiting == 2, "trial changed live state");
}
} // namespace

int main() {
    budget_guard();
    protect_prefix();
    release_slack();
    independent_trials();
    return 0;
}
