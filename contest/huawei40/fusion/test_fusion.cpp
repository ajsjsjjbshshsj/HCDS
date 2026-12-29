// Compile the exact submission in this test translation unit.
#define main hw40_submission_entry
#include "Solution.cpp"
#undef main

#include <stdexcept>
using namespace hw40;

void require(bool ok, const char *message) {
    if (!ok) throw std::runtime_error(message);
}

void add_request(Problem &p, int t, std::vector<int> length, std::vector<std::tuple<int, int, int>> edges) {
    p.requests.emplace_back();
    auto &r = p.requests.back();
    r.arrival = t;
    r.kernels.resize(length.size() + 1);
    for (int i = 0; i < int(length.size()); ++i) {
        r.kernels[i + 1].duration = length[i];
        p.total_duration += length[i];
        ++p.kernel_count;
    }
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

void copy_wakeup() {
    Problem p;
    p.count = 3;
    p.num_gpus = 2;
    p.concurrency = 2;
    p.capacity = {0, 100, 60};
    p.total_capacity = 160;
    p.requests.reserve(4);
    add_request(p, 0, {1, 150, 99}, {{1, 2, 39}, {1, 3, 1}});
    Engine e(p);
    e.rule.device = 2; // Force the sensitive prefix even if the default changes.
    Plan a;
    e.ingest(1);
    require(e.dispatch(a, Unlimited) && a.size() == 1 && a[0].gpu == 1, "prefix");
    add_request(p, 1, {1, 1}, {{1, 2, 61}});
    e.advance(2);
    e.ingest(2);
    Engine snapshot = e;
    require(e.dispatch(a, Unlimited) && a.size() == 3 && a[2].gpu == 2, "copy placement");
    require(e.used[1] == 40 && e.awaiting[1] == 1 && e.wake() == 3, "copy lifetime");
    e.advance(3);
    require(e.used[1] == 39 && e.dispatch(a, Unlimited) && a.back().id == 2 && a.back().start == 3,
            "missing wakeup");
    Plan b;
    require(snapshot.simulate(b, Unlimited) && b.size() == 4 && b[2].id == 2 && b[2].start == 3 &&
                snapshot.value() == 307,
            "offline wakeup");
    e.advance(4);
    require(e.dispatch(a, Unlimited), "finish second chain");
    e.advance(101);
    add_request(p, 100, {2, 1}, {{1, 2, 1}});
    e.ingest(3);
    require(e.simulate(b, Unlimited) && e.value() == 310, "online wakeup");
}

void no_search() {
    Problem p;
    p.count = 2;
    p.num_gpus = 2;
    p.concurrency = 1;
    p.capacity = {0, 4, 4};
    p.total_capacity = 8;
    p.requests.reserve(3);
    add_request(p, 0, {1, 10, 10}, {{1, 2, 2}, {1, 3, 2}});
    Engine e(p);
    e.ingest(1);
    Plan a;
    require(e.simulate(a, Unlimited) && a.size() == 3 && a[1].gpu != a[2].gpu && e.value() == 23,
            "cross GPU parallelism without search");
    e.advance(12);
    require(e.active() == 0 && e.pool.empty() && e.used[1] == 0 && e.used[2] == 0, "retired job");
    add_request(p, 20, {1, 1, 1}, {{1, 2, 2}, {2, 3, 2}});
    e.advance(21);
    e.ingest(2);
    Search s(e);
    s.probe(s.champion, Unlimited);
    require(s.valid(s.best, s.optimum) && s.optimum == 38, "prefix-aware objective");
    auto bad = s.best;
    bad[0].start = 20;
    require(!s.valid(bad, s.optimum), "fixed prefix");
    bad = s.best;
    bad.back() = bad.front();
    require(!s.valid(bad, s.optimum), "duplicate launch");
}

int main() {
    copy_wakeup();
    no_search();
    return 0;
}
