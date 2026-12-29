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

void placement_and_copy() {
    Problem p = single_card(1);
    p.num_gpus = 2;
    p.capacity = {0, 8, 8};
    p.total_capacity = 16;
    append(p, {1, 1}, {{1, 2, 1}});
    Engine e(p);
    e.rule.device = 7;
    e.used[1] = 5;
    const auto &graph = p.requests[1];
    require(e.pick(graph.kernels[1], 0) == 2, "new root should use free card");
    e.local[1] = 1;
    require(e.pick(graph.kernels[2], 0) == 1, "reclaim local input on busy card");
    e.load[1] = p.concurrency;
    require(e.pick(graph.kernels[2], 0) == 2, "spill when local card is full");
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
    SuffixRepair(p, 1, plan, score, 0.).sweep({});
    require(same(plan, initial) && score == 16, "no changes on expiry");
    SuffixRepair(p, 1, plan, score, Unlimited).sweep({});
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
    search.race({}, 0., 10);
    require(search.optimum == 21 && search.trials == 0, "expired race");
    search.race({}, Unlimited, 10);
    require(search.optimum == 11 && search.valid(search.best, 11), "parallel schedule");
    require(live.count == 4 && !live.busy && live.waiting == 2, "trial changed live state");
}
} // namespace

int main() {
    placement_and_copy();
    release_slack();
    independent_trials();
    return 0;
}
