#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC optimize("O3")
#endif

#include <algorithm>
#include <cerrno>
#include <ctime>
#include <climits>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <functional>
#include <queue>
#include <random>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#ifdef _WIN32
#include <io.h>
#else
#include <poll.h>
#include <unistd.h>
#endif

namespace hw40 {

struct Edge {
    int to;
    int size;
};

struct InEdge {
    int from;
    int size;
};

struct Kernel {
    int duration = 0;
    int indegree = 0;
    int input_size = 0;
    int output_size = 0;
    int upward_rank = 0;
    int position = 0, early = 0, unlock = 0, eligible = 0;
    int64_t exposure = 0;
    std::vector<Edge> outputs;
    std::vector<InEdge> inputs;
};

struct Request {
    int arrival = 0;
    int tensor_sum = 0;
    int total_work = 0;
    int crit_path = 0;
    int safe_peak = 0, ideal_peak = 0, edges = 0;
    int64_t exposure = 0;
    bool is_tree = false;
    std::vector<Kernel> kernels;
    std::vector<int> safe_order; // topological witness for serial completion
};

struct Problem {
    int count = 0;
    int num_gpus = 0;
    int concurrency = 0;
    std::vector<int> capacity; // 1-indexed, M_1 >= M_2 >= ... >= M_K
    int64_t total_capacity = 0;
    std::vector<Request> requests{1};
    int kernel_count = 0;
    int total_duration = 0;

    bool all_arrived() const { return int(requests.size()) == count + 1; }
    int deadline() const { return requests.back().arrival + total_duration; }
};

struct Launch {
    int id;
    int node;
    int start;
    int gpu;
};

// ---------------- Precomputation for each arriving DAG ----------------

static void compute_tree_safe_order(Request &r) {
    const int n = int(r.kernels.size()) - 1;
    std::vector<int> sub_peak(n + 1, 0);
    std::vector<int> parent_edge(n + 1, 0);
    for (int u = 1; u <= n; ++u) {
        for (const auto &e : r.kernels[u].outputs) {
            parent_edge[e.to] = e.size;
        }
    }
    // Depth-first memory ordering: children sorted ascending by (sub_peak[c] - parent_edge[c])
    std::vector<std::vector<int>> order_children(n + 1);
    for (int u = n; u >= 1; --u) {
        const auto &outs = r.kernels[u].outputs;
        std::vector<int> ch;
        ch.reserve(outs.size());
        for (const auto &e : outs) ch.push_back(e.to);
        std::sort(ch.begin(), ch.end(), [&](int a, int b) {
            int da = sub_peak[a] - parent_edge[a];
            int db = sub_peak[b] - parent_edge[b];
            if (da != db) return da < db;
            return parent_edge[a] > parent_edge[b];
        });
        int live = parent_edge[u] + r.kernels[u].output_size;
        int peak = live;
        live -= parent_edge[u];
        for (int c : ch) {
            peak = std::max(peak, live - parent_edge[c] + sub_peak[c]);
            live -= parent_edge[c];
        }
        sub_peak[u] = peak;
        order_children[u] = std::move(ch);
    }
    r.safe_order.clear();
    r.safe_order.reserve(n);
    std::vector<int> stk;
    stk.push_back(1);
    while (!stk.empty()) {
        int u = stk.back();
        stk.pop_back();
        r.safe_order.push_back(u);
        const auto &ch = order_children[u];
        for (int i = int(ch.size()) - 1; i >= 0; --i) {
            stk.push_back(ch[i]);
        }
    }
    r.safe_peak = sub_peak[1];
}

static void compute_dag_safe_order(Request &r) {
    const int n = int(r.kernels.size()) - 1;
    std::vector<int> indeg(n + 1);
    for (int v = 1; v <= n; ++v) indeg[v] = r.kernels[v].indegree;

    using Item = std::tuple<int, int, int>; // (net_delta, output_size, v)
    std::priority_queue<Item, std::vector<Item>, std::greater<Item>> pq;
    pq.emplace(r.kernels[1].output_size - r.kernels[1].input_size, r.kernels[1].output_size, 1);

    r.safe_order.clear();
    r.safe_order.reserve(n);
    int live = 0, peak = 0;
    while (!pq.empty()) {
        int v = std::get<2>(pq.top());
        pq.pop();
        r.safe_order.push_back(v);
        live += r.kernels[v].output_size;
        if (live > peak) peak = live;
        live -= r.kernels[v].input_size;
        for (const auto &e : r.kernels[v].outputs) {
            if (--indeg[e.to] == 0) {
                pq.emplace(r.kernels[e.to].output_size - r.kernels[e.to].input_size,
                           r.kernels[e.to].output_size, e.to);
            }
        }
    }
    r.safe_peak = peak;
}

static void preprocess_request(Request &r, const Problem &p) {
    const int n = int(r.kernels.size()) - 1;
    r.total_work = 0;
    bool tree = true;
    for (int v = 1; v <= n; ++v) {
        r.total_work += r.kernels[v].duration;
        if (v >= 2 && r.kernels[v].indegree != 1) tree = false;
    }
    r.is_tree = tree;

    for (int v = n; v >= 1; --v) {
        int best_child = 0;
        for (const auto &e : r.kernels[v].outputs) {
            best_child = std::max(best_child, r.kernels[e.to].upward_rank);
        }
        r.kernels[v].upward_rank = r.kernels[v].duration + best_child;
    }
    r.crit_path = r.kernels[1].upward_rank;

    if (tree) {
        compute_tree_safe_order(r);
    } else {
        compute_dag_safe_order(r);
    }

    // Ideal unlimited-lane lifetime, from producer allocation through consumption.
    // Charge the edge once, to its consumer. Keep integer areas until comparison.
    std::vector<std::pair<int, int>> events;
    for (int v = 1; v <= n; ++v) {
        Kernel &k = r.kernels[v];
        r.kernels[r.safe_order[v - 1]].position = v - 1;
        for (auto e : k.inputs) {
            const auto &src = r.kernels[e.from];
            k.early = std::max(k.early, src.early + src.duration);
        }
        for (auto e : k.inputs)
            k.exposure += int64_t(e.size) * (k.early + k.duration - r.kernels[e.from].early);
        for (auto e : k.outputs) k.unlock += r.kernels[e.to].indegree == 1;
        r.exposure += k.exposure;
        r.edges += k.indegree;
        while (k.eligible < p.num_gpus && p.capacity[k.eligible + 1] >= k.input_size + k.output_size)
            ++k.eligible;
        events.emplace_back(k.early, k.output_size);
        events.emplace_back(k.early + k.duration, -k.input_size);
    }
    std::sort(events.begin(), events.end());
    int used = 0;
    for (auto e : events) r.ideal_peak = std::max(r.ideal_peak, used += e.second);
}

// Fusion: event-driven scheduling with a constructive memory certificate.
using Cost = int64_t;
using Plan = std::vector<Launch>;
constexpr int Never = 1000000000;
double cpu() {
    auto now = std::clock();
    return now < 0 ? 1e6 : double(now) / CLOCKS_PER_SEC;
}

struct Policy {
    // One unit of area corresponds to one slot occupied for one time step.
    double area = .13, start = 1.08, span = .03, cap = 1.65, finish = .035;
    int device = 0, order = 0;
    double rootGate = 1.01, lead = 0;
    int promote = 0;
    bool guided = false, hold = false;
};

struct Cell {
    int degree = 0, gpu = 0, freeAt = 0;
    double target = 0;
};
struct Segment {
    int gain = 0, crest = 0;
};
Segment concat(Segment l, Segment r) { return {l.gain + r.gain, std::max(l.crest, l.gain + r.crest)}; }

// A job can be drained on GPU 1 after other certified jobs have left it.
// For each unissued node the extra peak is output, then inputs go away.
// Blocks avoid rescanning the whole graph for each speculative launch.
struct Job {
    int id = 0, remaining = 0, last = 0, running = 0;
    int live = 0, held = 0, need = 0, cursor = 0, version = 0;
    Cost exposure = 0;
    double weight = 1;
    const Request *graph = nullptr;
    std::vector<Cell> cells;
    std::vector<std::pair<double, int>> ready;
    std::vector<Segment> blocks;
    static constexpr int width = 16;
    Segment portion(int b) const {
        Segment x;
        int hi = std::min(int(graph->safe_order.size()), (b + 1) * width);
        for (int j = b * width; j < hi; ++j) {
            int v = graph->safe_order[j];
            if (cells[v].gpu) continue;
            const auto &k = graph->kernels[v];
            x.crest = std::max(x.crest, x.gain + k.output_size);
            x.gain += k.output_size - k.input_size;
        }
        return x;
    }
    int rise(int block) const {
        Segment x;
        for (int b = cursor / width; b < int(blocks.size()); ++b)
            x = concat(x, b == block ? portion(b) : blocks[b]);
        return x.crest;
    }
    Job() = default;
    Job(int i, const Request &r)
        : id(i), remaining(r.total_work), last(r.arrival), exposure(r.exposure), graph(&r),
          cells(r.kernels.size()) {
        for (int v = 1; v < int(cells.size()); ++v) cells[v].degree = r.kernels[v].indegree;
        for (int b = 0; b * width < int(r.safe_order.size()); ++b) blocks.push_back(portion(b));
    }
};
struct Key {
    double score;
    int idx, stamp;
    bool operator<(const Key &b) const { return score != b.score ? score > b.score : idx > b.idx; }
};
using Heap = std::priority_queue<Key>;
struct Engine {
    const Problem *p;
    Policy rule;
    bool speculative = false; // Private, discardable suffix simulation only.
    int lanes, now = 1, copyWake = Never, count = 0, edges = 0, busy = 0;
    Cost flow = 0, work = 0, occupied = 0, profile = 0;
    int horizon = 0, delay = 0, epoch = 0, waiting = 0;
    std::vector<int> used, load, awaiting, local;
    std::vector<Job> pool;
    std::vector<int> holes, drain;
    using Event = std::tuple<int, int, int>;
    std::priority_queue<Event, std::vector<Event>, std::greater<Event>> events;
    Heap roots, opened;
    explicit Engine(const Problem &input)
        : p(&input), lanes(p->num_gpus * p->concurrency), used(p->capacity.size()), load(used),
          awaiting(used), local(used) {}

    int wake() const { return events.empty() ? copyWake : std::min(copyWake, std::get<0>(events.top())); }
    Cost value() const { return flow + horizon + delay; }
    int active() const { return int(pool.size() - holes.size()); }
    double nodeRank(const Job &j, int v) const {
        const auto &r = *j.graph;
        const auto &k = r.kernels[v];
        if (rule.guided) return -j.cells[v].target;
        double z = k.upward_rank;
        if (rule.order == 1) z += .38 * k.duration;
        if (rule.order == 2) z -= .48 * k.duration;
        if (rule.order == 3 || rule.order == 4) {
            double release = double(k.input_size - k.output_size) / std::max(1, r.ideal_peak);
            z += r.crit_path * release * (rule.order == 3 ? .26 : .72);
        }
        if (rule.order == 4 || rule.order == 5)
            z += double(r.total_work) / r.safe_order.size() * (.4 * std::min(k.unlock, 5) - .12);
        return z;
    }
    double key(const Job &j) const {
        const Request &r = *j.graph;
        if (rule.guided) return -j.ready.front().first + .00000001 * j.remaining;
        double congestion = double(j.exposure) * lanes / p->total_capacity;
        double x = j.remaining + rule.area * congestion + rule.finish * r.total_work;
        if (rule.lead != 0) {
            const Kernel &k = r.kernels[j.ready.front().second];
            x += rule.lead * (std::max(k.upward_rank, j.last - now + 1) - double(j.remaining) / lanes);
        }
        x *= j.weight;
        return j.cells[1].gpu ? x : x * rule.start;
    }
    void enqueue(int i) {
        auto &j = pool[i];
        j.version = ++epoch;
        if (!j.ready.empty()) (j.cells[1].gpu ? opened : roots).push({key(j), i, j.version});
    }
    void unlock(int i, int v) {
        Job &j = pool[i];
        const int old = j.ready.empty() ? 0 : j.ready.front().second;
        j.ready.emplace_back(nodeRank(j, v), v);
        std::push_heap(j.ready.begin(), j.ready.end());
        if (!old || ((rule.guided || rule.lead != 0) && j.ready.front().second != old)) enqueue(i);
    }
    void adopt(Policy next) {
        rule = next;
        roots = Heap();
        opened = Heap();
        for (int i = 0; i < int(pool.size()); ++i) {
            auto &j = pool[i];
            if (!j.remaining) continue;
            const Request &r = *j.graph;
            j.weight = rule.span == 0 ? 1. : std::pow(double(r.crit_path) / r.total_work, rule.span);
            for (auto &e : j.ready) e.first = nodeRank(j, e.second);
            std::make_heap(j.ready.begin(), j.ready.end());
            enqueue(i);
        }
    }
    void ingest(int id) {
        int i;
        if (holes.empty()) {
            i = int(pool.size());
            pool.emplace_back();
        } else {
            i = holes.back();
            holes.pop_back();
        }
        const auto &r = p->requests[id];
        pool[i] = Job(id, r);
        auto &j = pool[i];
        j.weight = std::pow(double(r.crit_path) / r.total_work, rule.span);
        count += int(r.safe_order.size());
        edges += r.edges;
        work += r.total_work;
        ++waiting;
        unlock(i, 1);
    }
    void advance(int s) {
        now = s;
        if (s >= copyWake) {
            for (int g = 1; g <= p->num_gpus; ++g) {
                used[g] -= awaiting[g];
                occupied -= awaiting[g];
                awaiting[g] = 0;
            }
            copyWake = Never;
        }
        while (!events.empty() && std::get<0>(events.top()) <= s) {
            int end, i, v;
            std::tie(end, i, v) = events.top();
            events.pop();
            auto &j = pool[i];
            int g = j.cells[v].gpu;
            const auto &k = j.graph->kernels[v];
            --busy;
            --load[g];
            --j.running;
            used[g] -= k.input_size;
            occupied -= k.input_size;
            for (auto e : k.outputs)
                if (!--j.cells[e.to].degree) unlock(i, e.to);
            if (!j.remaining && !j.running) {
                holes.push_back(i);
                j = Job();
            }
        }
        if (!count && !busy) {
            // A gap between independent waves needs no historical job slots.
            pool.clear();
            holes.clear();
            roots = Heap();
            opened = Heap();
        }
    }

    // After all running kernels finish, only unconsumed outputs remain.
    // Pretend all of this request's live edges are first gathered onto GPU 1.
    // This upper bounds every transient copy. Requests without holdings there
    // can go last, since the sum of their individual edge sizes fits on GPU 1.
    bool certify(int i, int v, int g) {
        Job &j = pool[i];
        const Kernel &k = j.graph->kernels[v];
        const int held = j.held - local[1] + (g == 1 ? k.output_size : 0);
        const int live = j.live - k.input_size + k.output_size;
        if (j.held || held) {
            const int need = held ? live + j.rise(k.position / Job::width) - held : 0;
            // Check in reverse. Later jobs still hold their outputs when
            // this one runs. Sorting by increasing extra need is sufficient.
            int tail = 0, insert = -1, old = -1;
            for (int b = int(drain.size()) - 1; b >= 0; --b) {
                if (drain[b] == i) {
                    old = b;
                    continue;
                }
                const Job &h = pool[drain[b]];
                if (held && insert < 0 && h.need <= need) {
                    insert = b + 1;
                    tail += held;
                    if (tail + need > p->capacity[1]) return false;
                }
                tail += h.held;
                if (tail + h.need > p->capacity[1]) return false;
            }
            if (held && insert < 0) {
                insert = 0;
                if (tail + held + need > p->capacity[1]) return false;
            }
            if (old >= 0) {
                drain.erase(drain.begin() + old);
                if (insert > old) --insert;
            }
            if (held) drain.insert(drain.begin() + insert, i);
            j.need = need;
        }
        j.live = live;
        j.held = held;
        return true;
    }

    int pick(const Kernel &k, int avoid) const {
        int best = 0;
        double high = -1e50;
        for (int g = k.eligible; g >= 1; --g) {
            if (g == avoid || load[g] >= p->concurrency) continue;
            const int sz = k.input_size + k.output_size;
            const int cap = p->capacity[g], gap = cap - used[g] - sz + local[g];
            if (gap < 0) continue;
            const double loc = double(local[g]) / std::max(1, k.input_size);
            const double lane = double(load[g]) / p->concurrency;
            const double left = double(gap) / cap;
            const double rel = double(cap) / p->capacity[1];
            double merit;
            switch (rule.device) {
            case 7:
                // Leave the tightest free fragments for descendants whose
                // inputs are already there. Start a root on a freer GPU.
                if (!k.indegree) {
                    merit = left - lane;
                    break;
                }
                [[fallthrough]];
            case 1:
                merit = double(17 * local[g] - 10 * gap) / (10 * p->capacity[1]) - .025 * lane;
                break;
            case 2:
                merit = double(gap + 2 * local[g]) / p->capacity[1] - .12 * lane;
                break;
            case 3:
                merit = 1.7 * loc + .65 * left - lane;
                break;
            case 4:
                merit = .9 * left - .55 * lane + .30 * loc;
                break;
            case 5:
                merit = .16 * left + .36 * loc - lane - .63 * rel;
                break;
            case 6:
                merit =
                    k.indegree ? left - .75 * lane - .95 * rel : -double(gap) / p->capacity[1] - .14 * lane;
                break;
            default:
                // Leave headroom on cards that can run oversized joins.
                merit = left + .32 * loc - .58 * lane - .8 * rel + .77 * (double(sz) / cap);
            }
            if (merit > high) {
                best = g;
                high = merit;
            }
        }
        return best;
    }
    bool launch(int i, int v, Plan &out, bool forced = false) {
        Job &j = pool[i];
        const Request &r = *j.graph;
        const Kernel &k = r.kernels[v];
        if (!forced && rule.hold && busy && busy == lanes - 1 &&
            k.duration > 4 * double(r.total_work) / r.safe_order.size() && wake() - now > k.duration / 2)
            return false;
        for (auto e : k.inputs) local[j.cells[e.from].gpu] += e.size;
        int g = forced ? 1 : pick(k, 0);
        if (forced && (load[g] >= p->concurrency ||
                       used[g] + k.input_size + k.output_size - local[g] > p->capacity[g]))
            g = 0;
        while (g) {
            j.cells[v].gpu = g;
            if (speculative || certify(i, v, g)) break;
            j.cells[v].gpu = 0;
            // All GPUs other than 1 impose the same drain certificate.
            if (g == 1 && !forced)
                g = pick(k, 1);
            else
                g = 0;
        }
        if (g) {
            const int add = k.input_size + k.output_size - local[g];
            used[g] += add;
            occupied += add;
            for (auto e : k.inputs) {
                int src = j.cells[e.from].gpu;
                if (src != g && e.size) {
                    awaiting[src] += e.size;
                    copyWake = now + 1;
                }
            }
            ++load[g];
            ++busy;
            ++j.running;
            const int release = now + k.duration;
            events.emplace(release, i, v);
            j.cells[v].freeAt = release;
            if (!speculative) {
                j.blocks[k.position / Job::width] = j.portion(k.position / Job::width);
                while (j.cursor < int(r.safe_order.size()) && j.cells[r.safe_order[j.cursor]].gpu) ++j.cursor;
            }
            if (v == 1) {
                --waiting;
                delay = std::max(delay, now - r.arrival);
                profile += r.ideal_peak;
            }
            j.remaining -= k.duration;
            if (!j.remaining) profile -= r.ideal_peak;
            j.exposure -= k.exposure;
            --count;
            edges -= k.indegree;
            work -= k.duration;
            flow += std::max(0, release - 1 - j.last);
            j.last = std::max(j.last, release - 1);
            horizon = std::max(horizon, j.last);
            out.push_back({j.id, v, now, g});
        }
        for (auto e : k.inputs) local[j.cells[e.from].gpu] = 0;
        return g != 0;
    }

    bool chooseNode(int i, Plan &out) {
        auto &q = pool[i].ready;
        int n = int(q.size()), tried = 0;
        const int width = p->capacity[1] >= 3 * p->capacity.back() ? 10 : 5;
        bool ok = false;
        while (tried < n && tried < width) {
            std::pop_heap(q.begin(), q.end() - tried);
            ++tried;
            if (launch(i, q[n - tried].second, out)) {
                ok = true;
                break;
            }
        }
        if (ok) {
            q[n - tried] = q.back();
            q.pop_back();
        }
        for (int h = n - tried + 1; h <= int(q.size()); ++h) std::push_heap(q.begin(), q.begin() + h);
        return ok;
    }
    void clean(Heap &h) {
        while (!h.empty() && pool[h.top().idx].version != h.top().stamp) h.pop();
    }
    bool dispatch(Plan &out, double until) {
        Key later[18];
        int skips = 0;
        int probes = 0;
        while (busy < lanes && skips < 18) {
            if (++probes % 64 == 0 && cpu() > until) return false;
            clean(roots);
            clean(opened);
            if (roots.empty() && opened.empty()) break;
            bool first = !roots.empty() && (opened.empty() || waiting <= rule.promote ||
                                            roots.top().score < opened.top().score);
            if (first && profile && busy) {
                auto &j = pool[roots.top().idx];
                if (double(occupied) / p->total_capacity > rule.rootGate ||
                    double(profile + j.graph->ideal_peak) / p->total_capacity > rule.cap) {
                    if (opened.empty() || (skips < 4 && rule.device == 1)) {
                        if (skips >= 4) break;
                        later[skips++] = roots.top();
                        roots.pop();
                        continue;
                    }
                    first = false;
                }
            }
            auto &heap = first ? roots : opened;
            Key k = heap.top();
            heap.pop();
            if (chooseNode(k.idx, out))
                enqueue(k.idx);
            else
                later[skips++] = k;
        }
        for (int b = 0; b < skips; ++b) {
            auto k = later[b];
            (pool[k.idx].cells[1].gpu ? opened : roots).push(k);
        }
        if (!busy && count) {
            if (speculative) return false; // No progress and no drain witness.
            // Execute the first step of the certificate. With no outstanding
            // events, the first unissued DAG node is necessarily ready.
            clean(opened);
            clean(roots);
            int i = !drain.empty() ? drain.front() : !opened.empty() ? opened.top().idx : roots.top().idx;
            auto &j = pool[i];
            int v = j.graph->safe_order[j.cursor];
            if (j.cells[v].degree || !launch(i, v, out, true)) return false;
            j.ready.erase(std::find_if(j.ready.begin(), j.ready.end(),
                                       [v](const std::pair<double, int> &e) { return e.second == v; }));
            std::make_heap(j.ready.begin(), j.ready.end());
            enqueue(i);
        }
        return true;
    }
    bool simulate(Plan &plan, double until) {
        plan.clear();
        plan.reserve(count);
        int ticks = 0;
        while (count) {
            if (!dispatch(plan, until)) return false;
            if (!count) return true;
            int s = wake();
            if (s <= now || s >= Never || s > p->deadline()) return false;
            if ((++ticks & 31) == 0 && cpu() > until) return false;
            advance(s);
        }
        return true;
    }
};

struct Mix {
    double mem = 0, width = 0, load = 0, tree = 0;
    bool skew = false;
    explicit Mix(const Engine &s) {
        int n = 0;
        for (const auto &j : s.pool)
            if (j.remaining) {
                ++n;
                mem += double(j.exposure) * s.lanes / s.p->total_capacity;
                width += double(j.graph->total_work) / j.graph->crit_path;
                tree += j.graph->is_tree;
            }
        mem /= std::max<Cost>(1, s.work);
        load = width / s.lanes;
        tree /= std::max(1, n);
        width /= std::max(1, n);
        skew = s.p->capacity[1] > s.p->capacity.back() * 3;
    }
    Policy adapt(const Engine &s) const {
        Policy z;
        if (mem > .48 || skew) {
            z.area = .44;
            z.device = 1;
            z.cap = 1.36;
            z.order = 3;
        }
        if (mem > 1.4) {
            z.area = 1.5;
            z.cap = 1.17;
            z.start = 1.24;
            z.rootGate = .83;
        }
        if (width > 3 && load > 2) z.span = -.16;
        if (tree > .8 && mem < .35) z.order = 1;
        if (load < 1.3) {
            z.start = 1.01;
            z.cap = 2.4;
            z.lead = -.17;
        }
        if (s.lanes == 1) return {0, 1, 0, 4, 0, 1, 0};
        if (s.p->num_gpus == 1) z.rootGate = .76;
        return z;
    }
};

#ifndef FUSION_LEVEL
#define FUSION_LEVEL 8
#endif
#ifndef FUSION_LIMIT
#define FUSION_LIMIT 0.565
#endif
constexpr double Unlimited = 1e9;

// Local improvements are transactions against the exact suffix occupancy.
// Each GPU keeps a difference tree on integer time. At a tree node we need
// only the total change and largest prefix sum for memory and for slots.
class SuffixRepair {
    struct Diff {
        int lo = 0, hi = 0, m = 0, b = 0, peak = 0, width = 0;
    };
    struct Value {
        Cost flow = 0;
        int finish = 0, wait = 0;
        Cost score() const { return flow + finish + wait; }
    };
    const Problem &p;
    const int first, limit, extent;
    Plan &best;
    Cost &cost;
    const double stop;
    std::vector<Diff> tree;
    std::vector<int> root, offset, pos, fixed;
    Plan a;
    std::vector<std::vector<int>> mutable_nodes;
    std::vector<Value> values;
    std::vector<int> edits, order;
    int calls = 0, base = 1;
    bool changed = false, exhausted = false;

    bool over() {
        if (!exhausted && (tree.size() > 2400000 || ((++calls & 31) == 0 && cpu() >= stop)))
            exhausted = true;
        return exhausted;
    }
    const Kernel &spec(int v) const { return p.requests[a[v].id].kernels[a[v].node]; }
    int end(int v) const { return a[v].start + spec(v).duration; }
    int release(int v) const {
        int r = first, id = a[v].id;
        for (const auto &e : spec(v).inputs) r = std::max(r, end(offset[id] + e.from));
        return r;
    }
    int latest(int v) const {
        int r = limit, id = a[v].id;
        const auto &k = spec(v);
        for (const auto &e : k.outputs) r = std::min(r, a[offset[id] + e.to].start - k.duration);
        return r;
    }
    int update(int x, int l, int r, int t, int m, int b) {
        if (!x) {
            x = int(tree.size());
            tree.emplace_back();
        }
        if (r - l == 1) {
            auto &z = tree[x];
            z.peak = (z.m += m);
            z.width = (z.b += b);
            return x;
        }
        int mid = l + (r - l) / 2;
        // Recursive insertion may reallocate the pool.
        if (t < mid) {
            int h = update(tree[x].lo, l, mid, t, m, b);
            tree[x].lo = h;
        } else {
            int h = update(tree[x].hi, mid, r, t, m, b);
            tree[x].hi = h;
        }
        auto &z = tree[x];
        const auto &u = tree[z.lo];
        const auto &v = tree[z.hi];
        z.m = u.m + v.m;
        z.b = u.b + v.b;
        z.peak = std::max(u.peak, u.m + v.peak);
        z.width = std::max(u.width, u.b + v.width);
        return x;
    }
    void patch(int g, int t, int m, int b = 0) {
        if (m || b) root[g] = update(root[g], first, extent, t, m, b);
    }
    // Return one past the last overloaded tick in the requested interval.
    int skip(int x, int l, int r, int from, int to, int mem, int slots) const {
        const Diff &z = tree[x];
        if (l >= to || r <= from || (z.peak <= mem && z.width <= slots)) return 0;
        if (!x || r - l == 1) return std::min(to, r);
        int mid = l + (r - l) / 2;
        int h = skip(z.hi, mid, r, from, to, mem - tree[z.lo].m, slots - tree[z.lo].b);
        return h ? h : skip(z.lo, l, mid, from, to, mem, slots);
    }
    bool legal() const {
        for (int g = 1; g <= p.num_gpus; ++g) {
            const auto &x = tree[root[g]];
            if (x.peak > p.capacity[g] || x.width > p.concurrency || x.m || x.b) return false;
        }
        return true;
    }
    // A producer pays for its edge until the consumer starts on the
    // same card, or one tick longer on a copy. The consumer always owns
    // its entire input during [start, end). The two ranges meet exactly.
    void move(int v, int t, int g) {
        auto &old = a[v];
        const auto &k = spec(v);
        int b = offset[old.id];
        patch(old.gpu, old.start, -k.input_size - k.output_size, -1);
        patch(old.gpu, old.start + k.duration, k.input_size, 1);
        patch(g, t, k.input_size + k.output_size, 1);
        patch(g, t + k.duration, -k.input_size, -1);
        for (auto e : k.inputs) {
            int src = a[b + e.from].gpu;
            int before = old.start + (src != old.gpu), after = t + (src != g);
            if (before != after) {
                patch(src, before, e.size);
                patch(src, after, -e.size);
            }
        }
        if (old.gpu != g) {
            for (auto e : k.outputs) {
                const Launch &next = a[b + e.to];
                patch(old.gpu, next.start + (old.gpu != next.gpu), e.size);
                patch(g, next.start + (g != next.gpu), -e.size);
            }
        }
        old.start = t;
        old.gpu = g;
    }
    void refresh(int id) {
        int x = id + base;
        auto &f = values[x];
        f.finish = fixed[id];
        for (int v : mutable_nodes[id]) f.finish = std::max(f.finish, end(v) - 1);
        f.wait = a[offset[id] + 1].start - p.requests[id].arrival;
        f.flow = f.finish - p.requests[id].arrival;
        while ((x /= 2) > 0) {
            const auto &l = values[2 * x];
            const auto &r = values[2 * x + 1];
            values[x].flow = l.flow + r.flow;
            values[x].finish = std::max(l.finish, r.finish);
            values[x].wait = std::max(l.wait, r.wait);
        }
    }
    // Neutral moves can expose a gap for a descendant. They remain private
    // until the objective of a complete, feasible schedule strictly improves.
    void accept(int v, int u = 0) {
        edits.push_back(v);
        if (u) edits.push_back(u);
        if (values[1].score() >= cost) return;
        cost = values[1].score();
        for (int w : edits) best[pos[w]] = a[w];
        edits.clear();
        changed = true;
    }
    bool prepare(const Plan &prefix) {
        for (int i = 2; i <= p.count; ++i)
            offset[i] = offset[i - 1] + int(p.requests[i - 1].kernels.size()) - 1;
        for (auto e : prefix) {
            int v = offset[e.id] + e.node;
            a[v] = e;
            int until = end(v);
            fixed[e.id] = std::max(fixed[e.id], until - 1);
            if (until > first) {
                int m = spec(v).input_size;
                patch(e.gpu, first, m, 1);
                patch(e.gpu, until, -m, -1);
            }
        }
        for (int i = 0; i < int(best.size()); ++i) {
            auto e = best[i];
            int v = offset[e.id] + e.node;
            if (e.start < first || e.start > limit || a[v].gpu) return false;
            a[v] = e;
            pos[v] = i;
            mutable_nodes[e.id].push_back(v);
            order.push_back(v);
        }
        for (int v : order) {
            const auto &e = a[v];
            const auto &k = spec(v);
            patch(e.gpu, e.start, k.input_size + k.output_size, 1);
            patch(e.gpu, end(v), -k.input_size, -1);
            for (auto in : k.inputs) {
                int w = offset[e.id] + in.from, src = a[w].gpu;
                if (end(w) > e.start) return false;
                // Bring only still-live tensors from the fixed prefix.
                if (pos[w] < 0) patch(src, first, in.size);
                patch(src, e.start + (src != e.gpu), -in.size);
            }
            if (over()) return false;
        }
        for (int i = 1; i <= p.count; ++i) refresh(i);
        return legal() && values[1].score() == cost && cpu() < stop;
    }
    bool pull(int v) {
        const int r = release(v);
        const Launch old = a[v];
        if (r >= old.start) return false;
        const Kernel &k = spec(v);
        int when = old.start, device = old.gpu;
        int local[65] = {};
        for (auto e : k.inputs) local[a[offset[old.id] + e.from].gpu] += e.size;
        for (int j = 0; j < p.num_gpus && when > r; ++j) {
            int g = j == 0 ? old.gpu : (j < old.gpu ? j : j + 1);
            int room = p.capacity[g] - k.input_size - k.output_size;
            if (room < 0) continue;
            int s = r;
            for (int hit = 0; hit < 12 && s < when; ++hit) {
                if (over()) return false;
                int jump = skip(root[g], first, extent, s, std::min(old.start, s + k.duration),
                                room + local[g], p.concurrency - 1);
                if (jump) {
                    s = jump;
                    continue;
                }
                move(v, s, g);
                bool ok = legal();
                // End-of-use changes can still stretch an output lifetime.
                // A conflict at or beyond the old start cannot be skipped.
                if (!ok) jump = skip(root[g], first, extent, s, old.start, p.capacity[g], p.concurrency);
                move(v, old.start, old.gpu);
                if (ok) {
                    when = s;
                    device = g;
                    break;
                }
                if (!jump) break;
                s = jump;
            }
        }
        if (when == old.start) return false;
        move(v, when, device);
        refresh(old.id);
        accept(v);
        return true;
    }
    bool trade(int v, const std::vector<std::pair<int, int>> &calendar) {
        const Launch x = a[v];
        const int r = release(v);
        if (r >= x.start) return false;
        const auto &vk = spec(v);
        auto begin = std::lower_bound(calendar.begin(), calendar.end(), std::make_pair(r, 0));
        auto last = std::lower_bound(begin, calendar.end(), std::make_pair(x.start, 0));
        int count = int(last - begin), tries = 0;
        // Both ends of the idle window matter: early gaps give larger gains,
        // while a later shorter gap usually costs the displaced job less.
        for (int i = 0; i < std::min(96, count) && tries < 20; ++i) {
            int u = begin[(i & 1) ? count - 1 - i / 2 : i / 2].second;
            const Launch y = a[u];
            if (x.id == y.id || y.start < r || y.start >= x.start) continue;
            const auto &uk = spec(u);
            if (vk.input_size + vk.output_size > p.capacity[y.gpu]) continue;
            int due = latest(u);
            if (due <= y.start) continue;
            int slack = std::min(due, values[base + y.id].finish + 1 - uk.duration);
            // Swap into the vacated slot, or postpone a slack sibling of
            // another request until the critical kernel has run.
            const int shifts[] = {x.start, x.start + vk.duration - uk.duration, y.start + vk.duration,
                                  slack};
            for (int j = 0; j < 4; ++j) {
                int t = shifts[j], g = j < 2 ? x.gpu : y.gpu;
                if (t <= y.start || t > due || uk.input_size + uk.output_size > p.capacity[g]) continue;
                if ((j == 1 || j == 3) && t == shifts[j - 1]) continue;
                if (over()) return false;
                ++tries;
                move(v, y.start, y.gpu);
                move(u, t, g);
                bool valid = legal();
                if (valid) {
                    refresh(x.id);
                    refresh(y.id);
                    if (values[1].score() < cost) {
                        accept(v, u);
                        return true;
                    }
                }
                move(u, y.start, y.gpu);
                move(v, x.start, x.gpu);
                if (valid) {
                    refresh(x.id);
                    refresh(y.id);
                }
            }
        }
        return false;
    }
    bool important(int v) const {
        const auto &x = a[v];
        return (x.node == 1 && values[base + x.id].wait == values[1].wait) ||
               end(v) - 1 == values[base + x.id].finish;
    }

    // Start with one feasible order. Push loose work right, using the
    // original completion and first-start bounds of each request. Then
    // refill the freed intervals in a different request order.
    bool postpone(int v, int pass) {
        const Launch x = a[v];
        const int d = spec(v).duration;
        int hi = std::min(latest(v), values[base + x.id].finish + 1 - d);
        if (x.node == 1) hi = std::min(hi, values[1].wait + p.requests[x.id].arrival);
        if (hi <= x.start) return false;
        for (int t = hi; t > x.start && t > hi - 14; --t) {
            for (int j = 0; j < std::min(8, p.num_gpus); ++j) {
                if (over()) return false;
                int g = j ? 1 + (j + x.gpu - 1 + 7 * pass) % p.num_gpus : x.gpu;
                if (spec(v).input_size + spec(v).output_size > p.capacity[g]) continue;
                if (skip(root[g], first, extent, g == x.gpu ? std::max(t, end(v)) : t,
                         t + d, p.capacity[g], p.concurrency - 1)) continue;
                move(v, t, g);
                if (legal()) {
                    refresh(x.id);
                    accept(v);
                    return true;
                }
                move(v, x.start, x.gpu);
            }
        }
        return false;
    }

  public:
    void sweep(const Plan &prefix) {
        if (!prepare(prefix)) return;
        std::mt19937 dice(31871u);
        std::vector<int> jobs;
        for (int i = 1; i <= p.count; ++i) {
            if (mutable_nodes[i].empty()) continue;
            std::sort(mutable_nodes[i].begin(), mutable_nodes[i].end());
            jobs.push_back(i);
        }
        for (int pass = 0; pass < 24 && !over(); ++pass) {
            std::sort(jobs.begin(), jobs.end(), [&](int i, int j) {
                return std::tie(values[base+i].finish, i) < std::tie(values[base+j].finish, j);
            });
            if (pass % 3) {
                for (int k = 1; k < int(jobs.size()); ++k) {
                    if ((dice() & 1) == 0) continue;
                    int prev = k - 1 - dice() % std::min(k, 5);
                    std::swap(jobs[k], jobs[prev]);
                }
            }
            for (auto it = jobs.rbegin(); it != jobs.rend() && !over(); ++it) {
                auto &nodes = mutable_nodes[*it];
                for (auto v = nodes.rbegin(); v != nodes.rend() && !over(); ++v)
                    if (pass % 4 == 0 || dice() % 4) postpone(*v, pass);
            }
            for (int id : jobs)
                for (int v : mutable_nodes[id]) {
                    if (over()) break;
                    pull(v);
                }
        }
        if (changed)
            std::sort(best.begin(), best.end(), [](const Launch &x, const Launch &y) {
                return std::tie(x.start, x.id, x.node) < std::tie(y.start, y.id, y.node);
            });
    }
    SuffixRepair(const Problem &problem, int t, Plan &result, Cost &incumbent, double deadline)
        : p(problem), first(t), limit(p.deadline()), extent(limit + p.total_duration + 1), best(result),
          cost(incumbent), stop(deadline), root(p.num_gpus + 1), offset(p.count + 1),
          pos(p.kernel_count + 1, -1), fixed(p.count + 1), a(p.kernel_count + 1),
          mutable_nodes(p.count + 1) {
        while (base <= p.count) base *= 2;
        values.resize(2 * base);
        tree.reserve(128 + best.size() * 32);
        tree.emplace_back();
    }
    void run(const Plan &prefix) {
        if (!prepare(prefix)) return;
        for (int pass = 0; pass < 4 && cpu() < stop; ++pass) {
            bool found = false;
            std::sort(order.begin(), order.end(), [&](int l, int r) {
                // Cluster each job in topological order for gap insertion.
                int x = a[l].id, y = a[r].id;
                return std::tie(values[base + x].finish, l) < std::tie(values[base + y].finish, r);
            });
            for (int v : order) {
                if (over()) break;
                if (pull(v)) found = true;
            }
            if (cpu() >= stop || tree.size() > 2400000) break;
            std::vector<std::pair<int, int>> starts;
            for (int v : order) starts.emplace_back(a[v].start, v);
            std::sort(starts.begin(), starts.end());
            // Tackle the maximum first-start delay, then the makespan,
            // followed by each job's last kernel.
            int late = 0, tail = 0;
            for (int v : order) {
                const Launch &e = a[v];
                if (e.node == 1 && values[base + e.id].wait == values[1].wait) late = v;
                if (end(v) - 1 == values[1].finish) tail = v;
            }
            if (late && trade(late, starts)) found = true;
            if (tail && tail != late && trade(tail, starts)) found = true;
            for (int v : order) {
                if (over()) break;
                if (v != late && v != tail && important(v) && trade(v, starts)) found = true;
            }
            if (!found) break;
        }
        if (changed)
            std::sort(best.begin(), best.end(), [](const Launch &x, const Launch &y) {
                return std::tie(x.start, x.id, x.node) < std::tie(y.start, y.id, y.node);
            });
    }
};

void compact(const Problem &p, const Plan &prefix, int earliest, Plan &result, Cost &cost, double stop) {
    if (result.empty() || p.num_gpus > 64 || cpu() >= stop) return;
    SuffixRepair(p, earliest, result, cost, stop).run(prefix);
}

// Candidate generation. Request priority and per-kernel order are separate.
Policy alternative(int n, Policy adaptive) {
    switch (n) {
    case 0:
        return adaptive;
    case 1:
        return {0, 1, 0, 50, 0, 0, 0}; // SRPT
    case 2:
        return {.19, 1.03, -.10, 1.49, .03, 1, 3}; // pack
    case 3:
        return {.045, 1.12, .15, 1.85, 0, 0, 1};
    case 4:
        return {.9, 1.18, 0, 1.25, .13, 4, 4, .86};
    case 5:
        return {.05, 1.4, 0, 3., .02, 2, 2, .94, -.20};
    case 6:
        return {.025, 1., .47, 1.6, .02, 5, 5};
    case 7:
        return {2.2, 1.05, 0, 1.1, .05, 1, 3, .82};
    case 8:
        return {.31, 1.65, -.3, 2.5, .26, 3, 1, .73};
    case 9:
        return {.05, 1.1, 0, 2., .05, 4, 0, 1., .22};
    case 10:
        return {0, 1, 0, 3.2, .04, 1, 0, 1., 0, 4};
    case 11:
        return {.1, 1.01, .03, 1.35, 0, 6, 0};
    case 12:
        return {.48, 1.25, .35, 1.49, 0, 5, 2, .60};
    case 13:
        return {4, 1, 0, 2.1, .03, 0, 4};
    case 14:
        return {0, 1, -.53, 4.0, .02, 2, 0};
    case 15:
        return {.33, 2, 0, 20, .1, 3, 3, .47};
    case 16:
        return {.03, 1.1, 0, 2.3, .01, 0, 0, 1.0, 0, 0, false, true};
    case 17:
        return {0, 1.04, 0, 2.8, 0, 1, 0, 1., 0, 12};
    case 18:
        return {.1, 1.6, .12, 1.02, 0, 6, 1};
    default:
        return {.01, 1.04, 0, 1.15, .02, 5, 0};
    }
}

// Active jobs are indexed by reusable positions. Nothing in a guide refers
// to a job not yet visible. Every simulation starts at the same prefix.
struct Search {
    Engine &base;
    const Problem &p;
    const Mix mix;
    Policy champion;
    Plan best, temp;
    Cost optimum = INT64_MAX, lower;
    int trials = 0;
    double estimate = 0;
    std::vector<int> position, active, order, finish;
    std::vector<std::vector<int>> start;
    int lastRoot = -1, lag = 0;
    std::mt19937 random{174763u};
    bool dirty = true;
    bool flowFirst = false;
    Cost flowBound = 0;
    double unit() { return random() * (1. / 4294967296.); }

    explicit Search(Engine &src)
        : base(src), p(*src.p), mix(src), champion(mix.adapt(src)), position(p.requests.size()),
          finish(src.pool.size()), start(src.pool.size()) {
        Cost flow = src.flow;
        int end = src.horizon, wait = src.delay;
        for (int i = 0; i < int(base.pool.size()); ++i) {
            const auto &j = base.pool[i];
            if (!j.remaining) continue;
            active.push_back(i);
            position[j.id] = i;
            int done = std::max(j.last, base.now - 1 + (j.remaining + base.lanes - 1) / base.lanes);
            if (!j.cells[1].gpu) wait = std::max(wait, base.now - j.graph->arrival);
            for (int v = 1; v < int(j.cells.size()); ++v)
                if (!j.cells[v].gpu) done = std::max(done, base.now + j.graph->kernels[v].upward_rank - 1);
            flow += done - j.last;
            end = std::max(end, done);
        }
        lower = flow + end + wait;
        flowBound = 2 * flow + wait;
    }
    bool allowed(double limit) const { return optimum > lower && cpu() + estimate * 1.18 < limit; }
    void inspect() {
        if (!dirty) return;
        dirty = false;
        lag = base.delay;
        lastRoot = -1;
        for (int i : active) {
            finish[i] = base.pool[i].last;
            start[i].resize(base.pool[i].cells.size());
        }
        for (auto x : best) {
            const int i = position[x.id];
            start[i][x.node] = x.start;
            const auto &r = p.requests[x.id];
            finish[i] = std::max(finish[i], x.start + r.kernels[x.node].duration - 1);
            if (x.node == 1 && x.start - r.arrival > lag) {
                lag = x.start - r.arrival;
                lastRoot = i;
            }
        }
        order = active;
        std::sort(order.begin(), order.end(), [&](int a, int b) {
            return std::make_pair(finish[a], a) < std::make_pair(finish[b], b);
        });
    }
    // Set a virtual completion time for each request, then propagate it
    // backwards. In local moves only a subset of requests is disturbed.
    void guide(Engine &sim, Policy &pol, int pass) {
        inspect();
        pol.guided = true;
        pol.promote = 0;
        pol.hold = false;
        const int family = pass % 8;
        const bool local = pass >= 16;
        if (pass < 16) {
            if (pass % 3 == 0) pol.cap = 3;
            if (pass % 4 == 1) pol.device = 1;
            if (pass % 5 == 2) pol.device = 5;
        }
        std::vector<double> shifts(sim.pool.size());
        int focus = order.back();
        if (local) {
            int j = int(random() % order.size());
            if (family == 1 && lastRoot >= 0)
                focus = lastRoot;
            else if (family >= 2)
                focus = order[j];
            const auto &r = *sim.pool[focus].graph;
            shifts[focus] = -(.04 + .81 * unit() * unit()) * r.crit_path;
            if (family == 3 && j > 0) {
                shifts[focus] = finish[order[j - 1]] - finish[focus] - 1;
                shifts[order[j - 1]] = -shifts[focus];
            }
            if (family == 4 || family == 6) {
                // Shake a neighborhood of requests that share a late finish window.
                int window = std::min(int(order.size()) - j, 2 + int(random() % 6));
                for (int t = 0; t < window; ++t) {
                    int u = order[j + t];
                    shifts[u] += (unit() - .63) * sim.pool[u].graph->crit_path;
                }
            }
            if (unit() < .14) pol.device = random() % 7;
            if (unit() < .17) pol.cap = 1.05 + unit() * 2.;
        }
        if (pass >= 512 && pass < 520 && FUSION_LEVEL >= 5) {
            // Pick a high-delay request inside a random time window.
            int bestJob = order[random() % order.size()];
            int penalty = -1;
            for (int k = 0; k < 4; ++k) {
                int z = order[random() % order.size()];
                const Job &h = sim.pool[z];
                int slack = finish[z] - std::max(h.last, sim.now - 1 + h.remaining / sim.lanes);
                if (slack > penalty) {
                    penalty = slack;
                    bestJob = z;
                }
            }
            shifts[bestJob] -= std::max(1, penalty) * (.12 + .65 * unit());
            // Perturb competitors in the completion window of the chosen job.
            int length = sim.pool[bestJob].graph->crit_path;
            for (int i : order)
                if (i != bestJob && std::abs(finish[bestJob] - finish[i]) < length)
                    shifts[i] += length * (unit() - .29) * .24;
        }
        double blend = local ? unit() * unit() : (pass < 8 ? 1. : .53);
        double path = local ? (unit() < .45 ? .6 + .72 * unit() : 1.)
                            : (family == 1   ? .74
                               : family == 4 ? 1.27
                                             : 1.);
        double duration = local ? (unit() - .35) * .65 : (pass % 3 == 2 ? .41 : 0.);
        int rootLimit = Never;
        if ((pass == 6 || pass == 10 || (local && family == 5)) && lag > base.delay)
            rootLimit = int(lag * (local ? .53 + unit() * .42 : .8));
        Cost before = 0;
        for (int i : order) {
            Job &j = sim.pool[i];
            const Request &r = *j.graph;
            before += j.remaining;
            double due = finish[i] + 1.;
            if (!local) {
                if (family == 3 || family == 5) {
                    const double fill = base.now + double(before) / base.lanes;
                    due += (fill - due) * (family == 3 ? .50 : .94);
                }
                if (family == 7) due -= .29 * r.crit_path;
                if (family == 2) due += .35 * (std::max(j.last + 1, base.now + r.crit_path) - due);
            }
            for (int v = 1; v < int(j.cells.size()); ++v) {
                if (j.cells[v].gpu) continue;
                const auto &k = r.kernels[v];
                const double latest = due - path * k.upward_rank;
                double target =
                    start[i][v] + blend * (latest - start[i][v]) + shifts[i] + duration * k.duration;
                if (v == 1) target = std::min(target, double(r.arrival + rootLimit));
                j.cells[v].target = target;
            }
        }
    }
    void probe(Policy pol, double limit, int guided = -1, int shake = 0, bool online = false) {
        double tick = cpu();
        Engine sim = base;
        if (online && guided <= -2)
            traceGuide(sim, pol, -2 - guided);
        else if (guided >= 0)
            guide(sim, pol, guided);
        else
            pol.guided = false;
        if (online && pol.guided) {
            capture.resize(sim.pool.size());
            for (int i : active) {
                capture[i].clear();
                for (auto c : sim.pool[i].cells) capture[i].push_back(c.target);
            }
        }
        sim.adopt(pol);
        if (shake) {
            inspect();
            for (int k = 0; k < shake; ++k) {
                int i = active[random() % active.size()];
                if (k == 0 && trials % 4 == 0) i = order.back();
                if (k == 0 && trials % 4 == 1 && lastRoot >= 0) i = lastRoot;
                if (sim.pool[i].ready.empty()) continue;
                sim.pool[i].weight *= .57 + .88 * unit();
                sim.enqueue(i);
            }
        }
        ++trials;
        const bool complete = sim.simulate(temp, limit);
        const Cost rank = flowFirst ? 2 * sim.flow + sim.delay : sim.value();
        if (complete && rank < optimum) {
            optimum = rank;
            champion = pol;
            best.swap(temp);
            dirty = true;
            if (online) {
                // Save the exact ranks used by the winning simulation. The live
                // engine will commit only the next dispatch under these ranks.
                onlineGuide.clear();
                if (pol.guided) {
                    onlineGuide.resize(base.pool.size());
                    for (int i : active) onlineGuide[i].swap(capture[i]);
                }
            }
        }
        double dt = cpu() - tick;
        estimate = std::max(dt, .68 * estimate + .32 * dt);
    }
    std::vector<std::vector<double>> capture, onlineGuide;
    void tune(double limit, int burst) {
        // Early in a stream, the visible horizon is a poor predictor of the
        // final completion time. Keep the exact cost for wide bursts and trees.
        if (int(p.requests.size()) - 1 < p.count * 4 / 5 && mix.tree < .5 &&
            !mix.skew && mix.width < 3.) {
            flowFirst = true;
            lower = flowBound;
        }
        // When memory is scarce, test packing before pure remaining work.
        // The initial candidates matter when one arrival can fund only a few trials.
        constexpr int normal[] = {0, 1, 2, 3, 11, 4, 5, 6, 7, 8, 9, 16, 12, 13};
        constexpr int compactFirst[] = {0, 2, 11, 4, 3, 7, 1, 5, 6, 8, 9, 16, 12, 13};
        const int *ids = mix.mem > .48 && !mix.skew && mix.width < 2.8 ? compactFirst : normal;
        for (int k = 0; k < 14 && allowed(limit); ++k) {
            if (k && optimum == INT64_MAX) break;
            if (k == 3 || k == 6 || k == 9) probe(champion, limit, (k - 3) / 3, 0, true);
            if (allowed(limit)) probe(alternative(ids[k], mix.adapt(base)), limit, -1, 0, true);
        }
        if (optimum == INT64_MAX) return;
        // Extra planning can crowd out the next short job in a steady stream.
        // Use it for simultaneous bursts with broad parallel work or scarce large cards.
        if (FUSION_LEVEL >= 6 && burst > 1 && (mix.width > 2.8 || mix.skew) && active.size() > 1 &&
            allowed(limit)) {
            int extra = mix.width > 2.8 || mix.mem > .7 ? 22 : 9;
            for (int j = 0; j < extra && allowed(limit); ++j) {
                Policy q = champion;
                if (j % 5 == 1) q.device = (j / 5) % 2 ? 6 : 0;
                if (j % 5 == 2) q.device = 1;
                if (j % 6 == 1) q.cap = 2.4;
                probe(q, limit, 3 + j, 0, true);
            }
        }
#ifndef NOVA_NO_SPARSE
        // A single arrival in a lightly loaded stream may commit an entire
        // short suffix before the next arrival. Trace its actual blocking inputs.
        if (burst == 1 && active.size() >= 2 && mix.load < 1.45 && mix.width < 2.8 &&
            !mix.skew && mix.tree < .7 && base.count <= 120 &&
            Cost(base.now - 1) * base.lanes >= p.total_duration) {
            for (int r = 0; r < 18 && allowed(limit); ++r)
                probe(champion, limit, -2 - r, 0, true);
        }
#endif
        if (champion.guided)
            for (int i : active) {
                auto &c = base.pool[i].cells;
                for (int v = 1; v < int(c.size()); ++v) c[v].target = onlineGuide[i][v];
            }
        base.adopt(champion);
    }

    bool valid(const Plan &plan, Cost target) const {
        if (int(plan.size()) != base.count) return false;
        Engine check = base;
        int when = check.now;
        for (auto e : plan) {
            if (e.start < when || e.start > p.deadline() || e.gpu < 1 || e.gpu > p.num_gpus || e.id <= 0 ||
                e.id > p.count)
                return false;
            if (e.start != when) check.advance(when = e.start);
            int i = position[e.id];
            auto &j = check.pool[i];
            if (j.id != e.id || e.node < 1 || e.node >= int(j.cells.size()) || j.cells[e.node].gpu ||
                j.cells[e.node].degree)
                return false;
            auto &k = j.graph->kernels[e.node];
            int extra = k.output_size;
            for (auto f : k.inputs) {
                int src = j.cells[f.from].gpu;
                if (!src || j.cells[f.from].freeAt > when) return false;
                if (src != e.gpu) {
                    check.awaiting[src] += f.size;
                    extra += f.size;
                    check.copyWake = when + 1;
                }
            }
            if (++check.load[e.gpu] > p.concurrency || (check.used[e.gpu] += extra) > p.capacity[e.gpu])
                return false;
            int end = when + k.duration;
            j.cells[e.node].gpu = e.gpu;
            j.cells[e.node].freeAt = end;
            ++check.busy;
            ++j.running;
            check.events.emplace(end, i, e.node);
            j.remaining -= k.duration;
            if (e.node == 1) check.delay = std::max(check.delay, when - j.graph->arrival);
            check.flow += std::max(0, end - 1 - j.last);
            j.last = std::max(j.last, end - 1);
            check.horizon = std::max(check.horizon, j.last);
        }
        return check.value() == target;
    }
    // Every move is evaluated in a private simulation. Reward move families
    // for reductions in the objective and periodically explore all four.
    void neighborhoods(double until, int units) {
        if (active.size() < 2 || base.lanes == 1 || !allowed(until)) return;
        int rounds = std::min(2300, 1080000 / std::max(1, units));
        double wins[4] = {1, 1, 1, 1};
        int misses = 0;
        for (int r = 0; r < rounds && allowed(until); ++r) {
            inspect();
            int op = r % 4;
            if (unit() < .72) {
                double x = unit() * (wins[0] + wins[1] + wins[2] + wins[3]);
                for (op = 0; op < 3 && x > wins[op]; ++op) x -= wins[op];
            }
            const Cost old = optimum;
            Policy q = champion;
            if (unit() < .32) q.device = random() % 7;
            if (unit() < .35) q.cap = 1.05 + 2.7 * unit();
            if (op == 0) {
                // Rescue a late first start or tail under the current order.
                probe(q, until, 16 + (random() % 2));
            } else if (op == 1) {
                probe(q, until, 19 + (random() % 2));
            } else if (op == 2) {
                // Compress a randomly chosen subset towards its earliest
                // feasible prefix, preserving outside start priorities.
                probe(q, until, 512 + int(random() % 8));
            } else {
                probe(q, until, 16 + int(random() % 8));
            }
            wins[op] = .95 * wins[op] + .05;
            if (optimum < old) {
                wins[op] += std::min(4., 1. + 1500. * (old - optimum) / old);
                misses = 0;
            } else if (++misses > 410)
                break;
        }
    }
    void tighten(const Plan &fixed, double until) {
        if (FUSION_LEVEL < 4 || optimum <= lower || cpu() >= until) return;
        Plan patch = best;
        Cost improved = optimum;
        compact(p, fixed, base.now, patch, improved, until);
        if (improved < optimum && valid(patch, improved)) {
            optimum = improved;
            best.swap(patch);
            dirty = true;
        }
    }
    // FUSION_LEVEL enables cumulative ablations. 0 runs the dynamic core,
    // 1 adds strategy search, 2 deadlines, 3 online trials, 4 interval moves,
    // 5 adaptive neighborhoods, 6 deeper planning for parallel bursts,
    // 7 disposable suffixes, and 8 observed critical branches.
    // Retrace the job's actual slow branch. An upstream node can block
    // its child only if it is the last of the child's inputs to arrive.
    void traceGuide(Engine &sim, Policy &pol, int round) {
        inspect();
        pol.guided = true;
        pol.hold = false;
        pol.promote = 0;
        if (round % 5 == 2) pol.device = random() % 7;
        if (round % 7 == 3) pol.cap = 1. + 2. * unit();
        int i = order[random() % order.size()];
        if (round % 5 == 0 && lastRoot >= 0) i = lastRoot;
        if (round % 5 == 1) i = order.back();
        const double scale = .05 + .95 * unit() * unit();
        const double blend = round % 3 == 0 ? 0. : .33 * unit();
        for (int z : order) {
            auto &j = sim.pool[z];
            for (int v = 1; v < int(j.cells.size()); ++v) {
                if (j.cells[v].gpu) continue;
                double latest = finish[z] + 1. - j.graph->kernels[v].upward_rank;
                j.cells[v].target = start[z][v] + blend * (latest - start[z][v]);
            }
        }
        auto &j = sim.pool[i];
        const auto &r = *j.graph;
        int v = 0;
        for (int u = 1; u < int(j.cells.size()); ++u)
            if (!j.cells[u].gpu && start[i][u] + r.kernels[u].duration == finish[i] + 1) v = u;
        if (i == lastRoot && round % 5 == 0) v = 1;
        const double shift = 1. + scale * r.crit_path;
        while (v && !j.cells[v].gpu) {
            j.cells[v].target -= shift;
            int prev = 0, latest = 0;
            for (auto e : r.kernels[v].inputs) {
                int u = e.from;
                int at = j.cells[u].gpu ? j.cells[u].freeAt : start[i][u] + r.kernels[u].duration;
                if (at > latest) {
                    latest = at;
                    prev = u;
                }
            }
            v = prev;
        }
    }

    // Use spare CPU after normal planning. The online engine and the
    // mandatory pass must always carry a valid drain witness.
    void trySuffix(double limit, int units) {
        if (best.empty() || !p.all_arrived() || base.lanes == 1 || !allowed(limit)) return;
        const int first = std::min(120, 95000 / std::max(1, units));
        const int budget = first + (FUSION_LEVEL >= 8 ? std::min(1700, 1160000 / std::max(1, units)) : 0);
        for (int r = 0; r < budget && allowed(limit); ++r) {
#ifdef FUSION_STATS
            if (r == first) std::fprintf(stderr, "relax=%lld ", (long long)optimum);
#endif
            ++trials;
            const auto tick = cpu();
            Engine sim = base;
#ifndef DUO_CERTIFIED_ONLY
            sim.speculative = true;
#endif
            Policy pol = r < first && r < 20 ? alternative(r, mix.adapt(base)) : champion;
            pol.guided = false;
            if (r >= first) {
                pol = champion;
                traceGuide(sim, pol, r - first);
            } else if (r >= 20) {
                guide(sim, pol, r - 20);
                if (r % 3) pol.device = random() % 7;
            }
            sim.adopt(pol);
            if (sim.simulate(temp, limit) && sim.value() < optimum && cpu() < limit &&
                valid(temp, sim.value())) {
                optimum = sim.value();
                best.swap(temp);
                champion = pol;
                dirty = true;
            }
            double dt = cpu() - tick;
            estimate = std::max(dt, .68 * estimate + .32 * dt);
        }
    }
    // Generate competing orders independently of the incumbent. First
    // screen for flow, then re-optimize deadlines in each surviving basin.
    void race(const Plan &fixed, double limit, int units) {
        if (units <= 0 || !p.all_arrived() || base.lanes < 2 || active.size() < 2 || units > 15500 || best.empty() ||
            !allowed(limit)) return;
        const bool tight = mix.mem > .48 && mix.width < 2.8 && !mix.skew;
        const int starts = std::min(tight ? 96 : 144, 345000 / units);
        const int steps = std::min(tight ? 108 : 156, std::max(28, 115000 / units));
        std::vector<std::pair<Cost, int>> pool;
        std::vector<Policy> configs;
        std::mt19937 draws(199391u);
        auto roll = [&]() { return draws() * (1. / 4294967296.); };
        for (int t = 0; t < starts && allowed(limit); ++t) {
            Policy q;
            q.order = draws() % 6;
            q.device = draws() % 7;
            q.span = (roll() - .39) * .72;
            q.cap = 1.05 + roll() * 1.7;
            q.area = roll() * roll() * (mix.mem < .42 ? .36 : 1.8);
            q.start = 1 + .26 * roll();
            q.finish = roll() * .16;
            if (t % 5 == 0) {
                q.start = 1.8 + roll() * .7;
                q.finish = .2 + roll() * .15;
            }
            if (t % 3 == 1) q.promote = int(roll() * std::min(20, base.waiting));
            if (t % 5 == 3) q.lead = -.4 + roll() * .58;
            // Pack the narrow memory-bound graphs. Sample the admission
            // threshold jointly with local-input placement and graph size.
            if (tight) {
                q.device = t % 5 ? 1 : 6;
                q.cap = 1.39 + roll() * .48;
                q.area = roll() * roll() * 1.55;
                q.promote = 0;
                q.span *= .65;
            }
            const auto tick = cpu();
            Engine sim = base;
            sim.adopt(q);
            ++trials;
            if (sim.simulate(temp, limit)) {
                pool.emplace_back(sim.value(), int(configs.size()));
                configs.push_back(q);
            } else break;
            estimate = std::max(cpu() - tick, .85 * estimate);
        }
        std::sort(pool.begin(), pool.end());
        Cost last = -1;
        int finalists = 0;
        for (auto score : pool) {
            if (finalists >= 6 || !allowed(limit)) break;
            if (score.first == last) continue;
            last = score.first;
            ++finalists;
            Search alt(base);
            alt.random.seed(15137u + score.second);
            alt.probe(configs[score.second], limit);
            if (alt.best.empty()) break;
            for (int t = 0; t < steps && alt.allowed(limit); ++t)
                alt.probe(alt.champion, limit, t);
            alt.tighten(fixed, std::min(cpu() + .009, limit));
            trials += alt.trials;
            estimate = alt.estimate;
            if (alt.optimum < optimum && valid(alt.best, alt.optimum)) {
                best.swap(alt.best);
                optimum = alt.optimum;
                dirty = true;
            }
        }
    }
    void solve(const Plan &fixed) {
        const double startTime = cpu();
        // Mandatory constructive pass. Every optional pass can be interrupted.
        probe(champion, Unlimited);
        const double cap = FUSION_LIMIT;
        const double budget = std::max(0., cap - startTime);
        int units = base.count + base.edges / 3 + 3 * base.active();
        double init = startTime + .44 * budget;
        if (FUSION_LEVEL >= 1) {
            for (int k = 1; k < 20 && allowed(init); ++k) probe(alternative(k, mix.adapt(base)), init);
            for (int k = 1; k <= std::min(base.waiting, 35) && allowed(init); k += 1 + k / 3) {
                Policy q = champion;
                q.promote = k;
                probe(q, init);
            }
            int moves = std::min(155, 20 + 165000 / std::max(1, units));
            for (int k = 0; k < moves && allowed(init); ++k) {
                Policy q = champion;
                if (k % 4 == 0) q.device = random() % 7;
                if (k % 4 == 1) q.order = random() % 6;
                if (k % 4 == 2) q.cap = std::max(1., q.cap * (.8 + .44 * unit()));
                if (k % 4 == 3) q.area = unit() * unit() * 2.;
                if (k % 3 == 1) q.promote = int(unit() * unit() * std::min(26, base.waiting));
                probe(q, init, -1, 1 + int(unit() * unit() * std::min(16, int(active.size()))));
            }
        }
        double refine = startTime + .86 * budget;
        if (FUSION_LEVEL >= 2) {
            int dry = 0;
            int count = std::min(480, 54 + 385000 / std::max(1, units));
            for (int k = 0; k < count && allowed(refine); ++k) {
                Cost old = optimum;
                probe(champion, refine, k);
                dry = old == optimum ? dry + 1 : 0;
                if (dry > 110 && k > 150) break;
            }
        }
        if (FUSION_LEVEL >= 5 && units < 9000 && allowed(refine)) {
            tighten(fixed, std::min(cpu() + .013, refine));
            neighborhoods(startTime + .885 * budget, units);
        }
        tighten(fixed, cap);
#ifdef FUSION_STATS
        std::fprintf(stderr, "prior=%lld ", (long long)optimum);
#endif
        if (FUSION_LEVEL >= 7) {
            const Cost before = optimum;
            double until = cap;
#ifndef NOVA_NO_RACE
            // Tight narrow jobs often need another admission order. Spend
            // only a short slice on branch traces before trying new starts.
            if (mix.mem > .48 && mix.width < 2.8 && !mix.skew &&
                units >= 1400 && units <= 15500 && active.size() >= 2 && base.lanes > 1)
                until = std::min(cap, cpu() + .012);
#endif
            trySuffix(until, units);
#ifdef FUSION_STATS
            std::fprintf(stderr, "trace=%lld ", (long long)optimum);
#endif
            // Only an improved order can have exposed new insertion gaps.
            if (optimum < before && FUSION_LEVEL >= 8 && allowed(cap)) tighten(fixed, cap);
        }
        const double stop = std::min(.615, cap + .050);
#ifdef NOVA_STATS
        std::fprintf(stderr, "beforeRace=%lld ", (long long)optimum);
#endif
#ifndef NOVA_NO_RACE
        race(fixed, stop, units);
#endif
#ifdef NOVA_STATS
        std::fprintf(stderr, "afterRace=%lld ", (long long)optimum);
#endif
#ifndef NOVA_NO_SWEEP
        if (p.num_gpus <= 64 && base.lanes > 1 && optimum > lower && !best.empty() &&
            cpu() + .001 < stop) {
            Plan patch = best;
            Cost improved = optimum;
            SuffixRepair(p, base.now, patch, improved, stop).sweep(fixed);
            if (improved < optimum && valid(patch, improved)) {
                optimum = improved;
                best.swap(patch);
                dirty = true;
            }
        }
#endif
#ifdef FUSION_STATS
        std::fprintf(stderr, "suffix=%d active=%d edges=%d trials=%d V=%lld\n", base.count, base.active(),
                     base.edges, trials, (long long)optimum);
#endif
    }
};

struct Controller {
    const Problem &p;
    Engine state;
    Plan batch, fixed;
    double spent = 0, price = 0;
    int tuned = 0, pressureStreak = 0;
    bool packing = false;
    bool shouldPack() {
        const int lanes = state.lanes;
        if (p.count < 180 || lanes <= 1) return false;
        const bool deep = state.waiting >= lanes && state.busy * 3 >= 2 * lanes &&
                          state.occupied * 2 > p.total_capacity;
        if (!deep && !packing) {
            pressureStreak = 0;
            return false;
        }
        const Mix mix(state);
        const bool narrow = mix.width < 2.8 && mix.tree < .70 && !mix.skew;
        pressureStreak = deep && narrow ? pressureStreak + 1 : 0;
        if (!packing) return pressureStreak >= 3;
        return narrow && state.waiting * 2 >= lanes && state.occupied * 20 >= 7 * p.total_capacity;
    }
    explicit Controller(const Problem &input) : p(input), state(p) {}
    bool play(int s, int n) {
        state.advance(s);
        batch.clear();
        for (int i = int(p.requests.size()) - n; i < int(p.requests.size()); ++i) state.ingest(i);
        if (p.all_arrived()) {
            Search search(state);
            search.solve(fixed);
            batch.swap(search.best);
            return int(batch.size()) == state.count;
        }
        if (n) {
            int visible = int(p.requests.size()) - 1;
            bool fresh = state.active() == n;
            // Enter only on sustained contention. Leave at a lower watermark
            // to avoid rebuilding the heaps on every small load fluctuation.
            if (fresh) pressureStreak = 0;
            const bool wasPacking = packing;
            packing = !fresh && shouldPack();
            if (packing) {
                if (!wasPacking) state.adopt(alternative(2, Policy()));
            } else if (wasPacking || fresh || state.rule.guided || visible % 48 < n) {
                state.adopt(Mix(state).adapt(state));
            }
            double tick = cpu();
            double credit = .003 + .165 * visible / p.count - spent;
            double need = state.count + .4 * state.edges + 3. * state.active();
            int since = visible - tuned;
            if (!packing && FUSION_LEVEL >= 3 && tick < std::min(.275, double(FUSION_LIMIT)) &&
                credit > price * need * 2 && state.count >= 3 && (state.active() > 1 || state.lanes > 1) &&
                (need < 900 || since >= std::max(1, p.count / 52))) {
                double quantum = std::min(credit, .002 + .23 * since / p.count);
                Search sample(state);
                sample.tune(std::min(tick + quantum, double(FUSION_LIMIT)), n);
                double dt = cpu() - tick;
                spent += dt;
                if (sample.trials) price = dt / (need * sample.trials);
                tuned = visible;
            }
        }
        // Change placement for this tick only. The long queue must hold
        // several times the capacity of the entire elapsed stream.
        const int device = state.rule.device;
#ifndef NOVA_NO_SPILL
        if (n && !packing && state.lanes > 1 && state.waiting >= state.lanes &&
            state.work > 3 * Cost(state.lanes) * s && state.count >= 350) {
            const Mix load(state);
            if (!load.skew && load.width < 2.8 && load.tree < .7 && load.mem < .48)
                state.rule.device = 7;
        }
#endif
        if (!state.dispatch(batch, Unlimited)) return false;
        state.rule.device = device;
        fixed.insert(fixed.end(), batch.begin(), batch.end());
        return true;
    }
};

// ---------------- Fast POSIX I/O ----------------

namespace {

bool retry_io(int fd) {
    if (errno == EINTR) return true;
#ifndef _WIN32
    if (errno == EAGAIN || errno == EWOULDBLOCK) {
        pollfd descriptor{fd, static_cast<short>(fd == 0 ? POLLIN : POLLOUT), 0};
        int ready;
        do {
            ready = ::poll(&descriptor, 1, -1);
        } while (ready < 0 && errno == EINTR);
        return ready > 0 && !(descriptor.revents & POLLNVAL);
    }
#else
    (void)fd;
#endif
    return false;
}

class Reader {
    std::vector<unsigned char> buffer_;
    int pos_ = 0;
    int size_ = 0;

    int byte() {
        if (pos_ == size_) {
            do {
#ifdef _WIN32
                size_ = ::_read(0, buffer_.data(), unsigned(buffer_.size()));
#else
                size_ = int(::read(0, buffer_.data(), buffer_.size()));
#endif
            } while (size_ < 0 && retry_io(0));
            pos_ = 0;
            if (size_ <= 0) {
                const int result = size_ == 0 ? -1 : -2;
                size_ = 0;
                return result;
            }
        }
        return buffer_[pos_++];
    }

  public:
    Reader() : buffer_(65536) {}

    int number(bool boundary = false) {
        int c;
        do {
            c = byte();
        } while (c >= 0 && c <= 32);
        if (boundary && c == -1) return -1;
        if (boundary && c == '-' && byte() == '1') {
            c = byte();
            return c >= -1 && c <= 32 ? -1 : -2;
        }
        if (c < '0' || c > '9') return -2;
        int value = 0;
        do {
            const int digit = c - '0';
            if (value > (INT_MAX - digit) / 10) return -2;
            value = 10 * value + digit;
            c = byte();
        } while (c >= '0' && c <= '9');
        return c >= -1 && c <= 32 ? value : -2;
    }
};

bool send_bytes(const char *data, std::size_t length) {
    while (length) {
#ifdef _WIN32
        const int written = ::_write(1, data, unsigned(length));
#else
        const auto written = ::write(1, data, length);
#endif
        if (written < 0 && retry_io(1)) continue;
        if (written <= 0) return false;
        data += written;
        length -= std::size_t(written);
    }
    return true;
}

void append_int(std::string &text, int value, char separator) {
    char digits[16];
    char *end = digits + sizeof digits;
    char *first = end;
    *--first = separator;
    do {
        *--first = char('0' + value % 10);
        value /= 10;
    } while (value);
    text.append(first, std::size_t(end - first));
}

bool reply(std::string &text, const std::vector<Launch> &batch) {
    if (batch.empty()) return send_bytes("0\n", 2);
    text.clear();
    text.reserve(16 + 28 * batch.size());
    append_int(text, int(batch.size()), '\n');
    for (const auto &item : batch) {
        append_int(text, item.id, ' ');
        append_int(text, item.node, ' ');
        append_int(text, item.start, ' ');
        append_int(text, item.gpu, '\n');
    }
    return send_bytes(text.data(), text.size());
}

const int max_nodes = 131072;
const int max_edges = 4000000;
const int max_time = INT_MAX - 1;

bool read_request(Reader &input, Problem &p, int t, int &edge_budget) {
    if (input.number() != int(p.requests.size())) return false;
    const int n = input.number();
    const int edges = input.number();
    if (n <= 0 || n > max_nodes - p.kernel_count || edges < 0 || edges > edge_budget) return false;
    edge_budget -= edges;
    p.kernel_count += n;
    p.requests.emplace_back();
    Request &r = p.requests.back();
    r.arrival = t;
    r.kernels.resize(n + 1);
    for (int v = 1; v <= n; ++v) {
        const int d = input.number();
        if (d <= 0 || d > max_time - t - p.total_duration) return false;
        r.kernels[v].duration = d;
        p.total_duration += d;
    }
    for (int e = 0; e < edges; ++e) {
        const int u = input.number();
        const int v = input.number();
        const int size = input.number();
        if (u <= 0 || u >= v || v > n || size < 0 || size > INT_MAX - r.tensor_sum) return false;
        r.kernels[u].outputs.push_back({v, size});
        r.kernels[u].output_size += size;
        r.kernels[v].inputs.push_back({u, size});
        ++r.kernels[v].indegree;
        r.kernels[v].input_size += size;
        r.tensor_sum += size;
    }
    for (int v = 2; v <= n; ++v) {
        if (!r.kernels[v].indegree) return false;
    }
    preprocess_request(r, p);
    return true;
}

const char *interact() {
    Reader input;
    Problem p;
    p.count = input.number(true);
    if (p.count == 0 || p.count == -1) return nullptr;
    if (p.count < 0 || p.count > max_nodes) return "bad task count";
    p.num_gpus = input.number();
    if (p.num_gpus < 1 || p.num_gpus > 256) return "bad GPU count";
    p.concurrency = input.number();
    if (p.concurrency <= 0) return "bad concurrency";
    p.capacity.resize(p.num_gpus + 1);
    p.total_capacity = 0;
    for (int g = 1; g <= p.num_gpus; ++g) {
        p.capacity[g] = input.number();
        if (p.capacity[g] <= 0) return "bad capacity";
        p.total_capacity += p.capacity[g];
    }
    p.requests.reserve(p.count + 1);

    Controller player(p);
    std::string text;
    int edge_budget = max_edges;
    int previous = -1;
    int event = INT_MAX;

    for (;;) {
        const int t = input.number(true);
        if (t == -1) return nullptr;
        if (t <= previous || t >= max_time - p.total_duration) return "bad timestamp";
        previous = t;
        const int added = input.number();
        if (added < 0 || added > p.count + 1 - int(p.requests.size())) return "bad arrival count";
        if (!added && t < event) {
            if (!send_bytes("0\n", 2)) return "idle write failed";
            continue;
        }
        for (int i = 0; i < added; ++i) {
            if (!read_request(input, p, t, edge_budget)) return "invalid or incomplete graph";
        }

        if (!player.play(t + 1, added)) return "cannot complete schedule";
        if (!reply(text, player.batch)) return "reply failed";
        if (p.all_arrived()) return nullptr;
        event = player.state.wake() - 1;
    }
}

} // anonymous namespace
} // namespace hw40

int main() {
    const char *error = hw40::interact();
    if (!error) return 0;
    std::fprintf(stderr, "hw40: %s\n", error);
    return 1;
}
