#include "p3.hpp"

#include <algorithm>
#include <iterator>
#include <limits>
#include <queue>
#include <tuple>
#include <utility>

namespace hw40 {
namespace cross {

using Plan = std::vector<Launch>;
using Cost = std::int64_t;
using Finish = std::pair<int, int>; // inclusive end, flat node index

struct Later {
    bool operator()(const Launch& a, const Launch& b) const {
        return std::tie(a.start, a.id, a.node) > std::tie(b.start, b.id, b.node);
    }
};

struct Vertex {
    int id, node;
    int output = 0;
    int path = 0;
    std::vector<std::pair<int, int>> inputs; // flat producer index, tensor size
};

struct Job {
    int base = 0;
    int work = 0;
    int path = 0;
    Cost area = 0;
};

struct State {
    std::vector<int> free, busy, device, degree;
    std::vector<Finish> running;
};

// The live reader owns all requests. Never retain references into it across
// arrivals. A snapshot spans one search, and only includes received graphs.
struct Snapshot {
    const Problem& p;
    const int t;
    std::vector<Vertex> nodes;
    std::vector<Job> jobs;
    State initial;
    std::vector<int> last;
    int wait = 0;
    Cost lower = 0;
    int unstarted = 0;

    Snapshot(const Problem& problem, int tick, const Plan& issued)
        : p(problem), t(tick), nodes(p.kernel_count), jobs(p.requests.size()),
          last(jobs.size()) {
        State& s = initial;
        s.free = p.capacity;
        s.busy.resize(p.capacity.size());
        s.device.resize(nodes.size());
        s.degree.resize(nodes.size());
        int offset = -1;
        for (int i = 1; i < int(jobs.size()); ++i) {
            jobs[i].base = offset;
            const auto& kernels = p.requests[i].kernels;
            for (int v = int(kernels.size()) - 1; v > 0; --v) {
                Vertex& u = nodes[offset + v];
                u.id = i;
                u.node = v;
                u.inputs.reserve(kernels[v].indegree);
                s.degree[offset + v] = kernels[v].indegree;
                for (auto e : kernels[v].outputs) {
                    auto& next = nodes[offset + e.to];
                    next.inputs.emplace_back(offset + v, e.size);
                    u.output += e.size;
                    u.path = std::max(u.path, next.path);
                }
                u.path += kernels[v].duration;
            }
            offset += int(kernels.size()) - 1;
        }

        // At the end of t every already-issued transfer has left the source.
        // Consumers still running own ALL their inputs, local and remote.
        for (const Launch& l : issued) {
            const int x = jobs[l.id].base + l.node;
            s.device[x] = l.gpu;
            const Kernel& k = kernel(x);
            const int end = l.start + k.duration - 1;
            last[l.id] = std::max(last[l.id], end);
            if (l.node == 1) wait = std::max(wait, l.start - p.requests[l.id].arrival);
            if (end > t) {
                s.running.emplace_back(end, x);
                ++s.busy[l.gpu];
                s.free[l.gpu] -= k.input_size;
            } else {
                for (auto e : k.outputs) --s.degree[jobs[l.id].base + e.to];
            }
        }
        for (int x = 0; x < int(nodes.size()); ++x) {
            if (s.device[x]) continue;
            const Vertex& u = nodes[x];
            Job& j = jobs[u.id];
            const auto& k = kernel(x);
            j.work += k.duration;
            unstarted += k.duration;
            j.path = std::max(j.path, u.path);
            j.area += Cost(k.duration) * (k.input_size + u.output);
            // Unlaunched consumers pin each input on the actual producer.
#ifdef HW40_P4
            for (const auto& input : u.inputs) {
                const int src = input.first, size = input.second;
#else
            for (auto [src, size] : u.inputs) {
#endif
                if (s.device[src]) s.free[s.device[src]] -= size;
            }
        }
        const int slots = (int(p.capacity.size()) - 1) * p.concurrency;
        int max_end = 0, max_wait = wait;
        for (int i = 1; i < int(jobs.size()); ++i) {
            const Job& j = jobs[i];
            const int arrival = p.requests[i].arrival;
            if (!last[i]) max_wait = std::max(max_wait, t + 1 - arrival);
            const int span = std::max(j.path, (j.work + slots - 1) / slots);
            const int end = j.work ? std::max(last[i], t + span) : last[i];
            lower += end - arrival;
            max_end = std::max(max_end, end);
        }
        lower = objective(lower, max_end, max_wait);
    }

    Cost objective(Cost sum, int max_end, int max_wait) const {
        // A future arrival can supersede both maxima. Keep the accumulated
        // cost of visible jobs dominant until the last batch fixes the horizon.
        return (p.all_arrived() ? sum : 3 * sum) + max_end + max_wait;
    }

    const Kernel& kernel(int x) const {
        const Vertex& u = nodes[x];
        return p.requests[u.id].kernels[u.node];
    }

    Cost value(const Plan& plan) const {
        auto completion = last;
        int max_wait = wait, max_end = 0;
        for (const auto& l : plan) {
            const auto& r = p.requests[l.id];
            completion[l.id] = std::max(completion[l.id], l.start + r.kernels[l.node].duration - 1);
            if (l.node == 1) max_wait = std::max(max_wait, l.start - r.arrival);
        }
        Cost sum = 0;
        for (int i = 1; i < int(completion.size()); ++i) {
            sum += completion[i] - p.requests[i].arrival;
            max_end = std::max(max_end, completion[i]);
        }
        return objective(sum, max_end, max_wait);
    }
};

struct Rule {
    int area;  // cost of endpoint memory-time, relative to one slot
    int path;  // credit for long serial tails
    bool pack; // keep large free regions intact vs spread allocations
};

const Rule rules[] = {
    {0, 0, true}, {4, 1, false}, {2, 2, true}, {0, 1, false},
    {8, 0, true}, {1, 0, false}, {0, 2, true}, {2, 1, false}
};

using Ranks = std::vector<Cost>;

struct Placement {
#ifdef HW40_P4
    Placement(bool packed = false, int at = 0, bool guarded = false,
              int credit = 0, int wait = 0)
        : pack(packed), promote(at), protect(guarded), urgency(credit), wait_target(wait) {}
#endif
    bool pack;
    int promote = 0; // first start time at which waiting roots jump the queue
    bool protect = false;
    int urgency = 0; // quarter units of critical-path credit
    int wait_target = 0;
};

Ranks priorities(const Snapshot& a, Rule rule) {
    Ranks key(a.jobs.size());
    const int capacity = a.p.capacity[1];
    for (int i = 1; i < int(key.size()); ++i) {
        const Job& j = a.jobs[i];
        key[i] = Cost(4 * j.work - rule.path * j.path) * capacity
               + rule.area * j.area * a.p.concurrency;
    }
    return key;
}

class Simulation {
    const Snapshot& a_;
    const Problem& p_;
    State s_;
    const Ranks& ranks_;
    const P3Mode stage_;
    const Placement policy_;
    Ranks due_;
    using Ticket = std::tuple<Cost, int, int, int>;
    using Queue = std::priority_queue<Ticket, std::vector<Ticket>, std::greater<Ticket>>;
    Queue ready_, roots_;
    std::priority_queue<Finish, std::vector<Finish>, std::greater<Finish>> ends_;
    std::vector<int> local_, returned_, blocked_;
    int slots_;
    int writers_ = 0;

    void enqueue(int x) {
        const Vertex& u = a_.nodes[x];
        auto& queue = u.node == 1 ? roots_ : ready_;
        Cost key = policy_.urgency
            ? due_[u.id] - Cost(policy_.urgency) * int(p_.capacity.size() - 1) * p_.concurrency * u.path
            : ranks_[u.id];
        if (u.node == 1 && policy_.wait_target) {
            // Cap a root's virtual due date relative to its OWN arrival.
            // Starting every late arrival in the same wave can pin memory.
            const int delay = p_.requests[u.id].arrival + policy_.wait_target - a_.t;
            key = std::min(key, Cost(4) * int(p_.capacity.size() - 1) * p_.concurrency * delay);
        }
        queue.emplace(key, u.id, -u.path, x);
    }

    void release_sources(int x, int dest, std::vector<int>& result) {
#ifdef HW40_P4
        for (const auto& input : a_.nodes[x].inputs) {
            const int src = input.first, size = input.second;
#else
        for (auto [src, size] : a_.nodes[x].inputs) {
#endif
            const int g = s_.device[src];
            if (g != dest) result[g] += size;
        }
    }

    void finish(int start) {
        while (!ends_.empty() && ends_.top().first < start) {
            const int x = ends_.top().second;
            ends_.pop();
            const int g = s_.device[x];
            --s_.busy[g];
            ++slots_;
            const auto& k = a_.kernel(x);
            if (g == 1 && !k.outputs.empty()) --writers_;
            s_.free[g] += k.input_size;
            // In the first two ablations remote sources deliberately stay
            // reserved until the consumer completes. They start from P2.
            if (stage_ != P3Mode::Dynamic) release_sources(x, g, s_.free);
            const int base = a_.jobs[a_.nodes[x].id].base;
            for (auto e : k.outputs) if (--s_.degree[base + e.to] == 0) enqueue(base + e.to);
        }
    }

    bool place(int x, int start, Plan& out) {
        const Vertex& u = a_.nodes[x];
        const Kernel& k = a_.kernel(x);
        const int home = stage_ == P3Mode::Leaves && !k.outputs.empty()
                         ? s_.device[a_.jobs[u.id].base + 1] : 0;
        std::fill(local_.begin(), local_.end(), 0);
#ifdef HW40_P4
        for (const auto& input : u.inputs) local_[s_.device[input.first]] += input.second;
#else
        for (auto [src, size] : u.inputs) local_[s_.device[src]] += size;
#endif
        const int volume = k.input_size + u.output;
        int best = 0;
        for (int g = 1; g < int(s_.free.size()); ++g) {
            if (s_.busy[g] >= p_.concurrency || (home && g != home)) continue;
            if (g == 1 && policy_.protect && u.node == 1 && writers_) continue;
            if (s_.free[g] < volume - local_[g]) continue;
            // Local inputs avoid a second buffer. Among equal-sized copies,
            // alternate tight packing and leaving more headroom on this card.
            if (!best || local_[g] > local_[best] ||
                (local_[g] == local_[best] &&
                 (policy_.pack ? s_.free[g] < s_.free[best] : s_.free[g] > s_.free[best]))) best = g;
        }
        if (!best) return false;
        s_.device[x] = best;
        s_.free[best] -= volume - local_[best];
        ++s_.busy[best];
        if (best == 1 && !k.outputs.empty()) ++writers_;
        --slots_;
        if (stage_ == P3Mode::Dynamic) release_sources(x, best, returned_);
        ends_.emplace(start + k.duration - 1, x);
        out.push_back({u.id, u.node, start, best});
        return true;
    }

public:
    Simulation(const Snapshot& a, const Ranks& ranks, P3Mode stage, Placement policy)
        : a_(a), p_(a.p), s_(a.initial), ranks_(ranks), stage_(stage), policy_(policy),
          local_(p_.capacity.size()), returned_(p_.capacity.size()),
          slots_(int(local_.size() - 1) * p_.concurrency - int(s_.running.size())) {
        if (policy_.urgency) {
            // Approximate a request's due date by its position in a fluid
            // schedule on K*B slots. A long branch can start ahead of a
            // short, non-critical sibling in a higher-ranked request.
            std::vector<std::pair<Cost, int>> order;
            for (int i = 1; i < int(ranks_.size()); ++i) {
                if (a.jobs[i].work) order.emplace_back(ranks_[i], i);
            }
            std::sort(order.begin(), order.end());
            due_.resize(ranks_.size());
            Cost sum = 0;
            for (const auto& item : order) {
                sum += 4 * a.jobs[item.second].work;
                due_[item.second] = sum;
            }
        }
        for (auto e : s_.running) {
            ends_.push(e);
            if (s_.device[e.second] == 1 && !a_.kernel(e.second).outputs.empty()) ++writers_;
        }
        for (int x = 0; x < int(a.nodes.size()); ++x) {
            if (!s_.device[x] && !s_.degree[x]) enqueue(x);
        }
    }

    bool run(std::size_t count, const SearchBudget& budget, Plan& out) {
        out.clear();
        out.reserve(count);
        int start = a_.t + 1;
        int attempts = 0;
        while (out.size() < count) {
            finish(start);
            // Bound the number of blocked items reexamined at each event.
            const bool urgent = policy_.promote && start >= policy_.promote;
            while (slots_ && (!ready_.empty() || !roots_.empty()) && blocked_.size() < 48) {
                if ((attempts++ & 255) == 0 && !budget.available()) return false;
                const bool root = ready_.empty() ||
                                  (!roots_.empty() && (urgent || roots_.top() < ready_.top()));
                auto& queue = root ? roots_ : ready_;
                const int x = std::get<3>(queue.top());
                queue.pop();
                if (!place(x, start, out)) blocked_.push_back(x);
            }
            for (int x : blocked_) enqueue(x);
            blocked_.clear();
            // All allocations of this tick have been charged. Only now may
            // source copies fund launches, starting on the following tick.
            bool copied = false;
            for (int g = 1; g < int(returned_.size()); ++g) {
                if (returned_[g]) {
                    s_.free[g] += returned_[g];
                    returned_[g] = 0;
                    copied = true;
                }
            }
            if (ends_.empty()) return false; // no progress: reject the WHOLE trial
            start = copied && slots_ && (!ready_.empty() || !roots_.empty())
                    ? start + 1 : ends_.top().first + 1;
        }
        return budget.available();
    }
};

// Only break ties before the last arrival. Starting a smaller output on
// a smaller card leaves room for large, currently unknown requests.
Cost pressure(const Snapshot& a, const Plan& plan) {
    Cost used = 0;
    for (const auto& l : plan) {
        if (l.start != a.t + 1) continue;
        const int x = a.jobs[l.id].base + l.node;
        used += Cost(a.nodes[x].output) * a.p.capacity[l.gpu];
    }
    return used;
}

}  // namespace cross

P3::P3(const Problem& p, P3Options options)
    : p_(p), options_(options), original_(p, P2Options(P2Mode::Search,
          SearchBudget(std::min(350, options.budget.limit_ms), options.budget.now))),
      tails_(p.capacity.size()) {}

int P3::next_change(int t) const {
    if (!rolling_) return original_.next_change(t);
    return pending_.empty() ? std::numeric_limits<int>::max() : pending_.front().start + shift_ - 1;
}

void P3::append(int t) {
    // Keep a complete feasible continuation even if the first trial times out.
    // After a mixed placement tails_ starts at the GLOBAL last finish, since
    // a source with no running kernels can still own tensors needed elsewhere.
    while (known_ + 1 < int(p_.requests.size())) {
        const int id = ++known_;
        const Request& r = p_.requests[id];
        int best = 1;
        for (int g = 2; g < int(tails_.size()); ++g) {
            if (p_.capacity[g] < r.tensor_sum) break;
            if (std::max(t - shift_, tails_[g]) <= std::max(t - shift_, tails_[best])) best = g;
        }
        int& end = tails_[best];
        end = std::max(t - shift_, end);
        for (int v = 1; v < int(r.kernels.size()); ++v) {
            pending_.push_back({id, v, end + 1, best});
            std::push_heap(pending_.begin(), pending_.end(), cross::Later{});
            end += r.kernels[v].duration;
        }
    }
}

void P3::improve(int t, const SearchBudget& budget) {
    using namespace cross;
    if (!budget.available() || pending_.empty()) return;
    const Snapshot start(p_, t, issued_);
    if (shift_) {
        for (auto& l : pending_) l.start += shift_;
        for (auto& end : tails_) end += shift_;
        shift_ = 0;
    }
    Cost best = start.value(pending_);
    if (p_.all_arrived() && best == start.lower) return;
    Plan candidate;
    Ranks best_ranks;
    Placement best_policy{};
    bool improved = false;
    auto test = [&](P3Mode stage, const Ranks& ranks, Placement policy) {
        if (!budget.available() || (best == start.lower && p_.all_arrived())) return;
        Simulation trial(start, ranks, stage, policy);
        if (!trial.run(pending_.size(), budget, candidate)) return;
        const Cost value = start.value(candidate);
        if (value > best || (value == best && (p_.all_arrived() ||
            pressure(start, candidate) >= pressure(start, pending_)))) return;
        best = value;
        pending_.swap(candidate);
        improved = true;
        if (stage == P3Mode::Dynamic) {
            best_ranks = ranks;
            best_policy = policy;
        }
    };

    if (!rolling_) {
        for (P3Mode stage : {P3Mode::Leaves, P3Mode::Split}) {
            for (int i = 0; i < 2; ++i) {
                test(stage, priorities(start, rules[i]), {rules[i].pack});
            }
            if (stage == options_.mode) break;
        }
    }
    if (options_.mode >= P3Mode::Dynamic) {
        const int slots = p_.concurrency * (int(p_.capacity.size()) - 1);
        const int scale = (start.unstarted + slots - 1) / slots;
        const int n = int(start.nodes.size());
#ifdef HW40_P4
        const int count = int(sizeof rules / sizeof rules[0]);
#else
        const int count = int(std::size(rules));
#endif
        // Large graphs get the bounded list policies first. The additional
        // due-date sweeps and local changes are for small graphs only.
        const int waves = !p_.all_arrived() ? 2 : (n > 3000 ? 1 : 8);
        const int eighths[] = {0, 4, 3, 5, 2, 6, 1, 7};
        for (int w = 0; w < waves && budget.available(); ++w) {
            const int promote = w ? t + 1 + scale * eighths[w] / 8 : 0;
            for (int i = 0; i < count; ++i) {
                test(P3Mode::Dynamic, priorities(start, rules[i]), {rules[i].pack, promote});
            }
            if (best == start.lower) break;
        }
        test(P3Mode::Dynamic, priorities(start, rules[0]), {true, 0, true});
        if (n <= 3000 && best > start.lower && budget.available()) {
            for (int urgency : {4, 2, 6, 3, 5}) {
                for (int i = 0; i < count; ++i) {
                    if (best == start.lower || !budget.available()) break;
                    const auto ranks = priorities(start, rules[i]);
                    test(P3Mode::Dynamic, ranks, {rules[i].pack, 0, false, urgency});
                    if (p_.all_arrived()) {
                        for (int wave : {4, 2, 1, 3, 5}) {
                            test(P3Mode::Dynamic, ranks,
                                 {rules[i].pack, t + 1 + scale * wave / 8, false, urgency});
                        }
                        if (t != p_.requests[1].arrival) {
                            for (int weight : {2, 3, 4, 5}) {
                                test(P3Mode::Dynamic, ranks,
                                     {rules[i].pack, 0, false, urgency, 1 + scale * weight / 8});
                            }
                        }
                    }
                }
            }
        }
        // Coordinate search over request order. Only change the incumbent
        // after an entire legal replay. Most large instances skip this loop.
        if (!best_ranks.empty() && n <= 3000 && start.jobs.size() > 2) {
            const int limit = p_.all_arrived() ? std::min(560, 220000 / n) : std::min(40, 10000 / n);
            int tries = 0;
            for (int percent : {-15, 15, -7, 7, -30, 30, -4, 4, -10, 10, -6, 6}) {
                for (int i = 1; i < int(start.jobs.size()) && tries < limit; ++i) {
                    if (best == start.lower || !budget.available()) break;
                    if (!start.jobs[i].work) continue;
                    Ranks changed = best_ranks;
                    changed[i] += changed[i] * percent / 100;
                    test(P3Mode::Dynamic, changed, best_policy);
                    ++tries;
                }
                if (tries >= limit || best == start.lower || !budget.available()) break;
                if (!p_.all_arrived()) continue;
                for (int wave = 1; wave <= 12; ++wave) {
                    auto alternate = best_policy;
                    if (alternate.wait_target) alternate.wait_target = 1 + scale * wave / 16;
                    else alternate.promote = t + 1 + scale * wave / 16;
                    test(P3Mode::Dynamic, best_ranks, alternate);
                }
            }
        }
    }
    if (improved && !p_.all_arrived()) {
        int last = 0;
        for (int end : start.last) last = std::max(end, last);
        for (const auto& l : pending_) {
            last = std::max(last, l.start + p_.requests[l.id].kernels[l.node].duration - 1);
        }
        std::fill(tails_.begin(), tails_.end(), last);
        std::make_heap(pending_.begin(), pending_.end(), Later{});
    }
}

std::vector<Launch> P3::step(int t) {
    if (options_.mode == P3Mode::Online && !p_.all_arrived() && p_.requests.size() > 1) {
        rolling_ = true;
    }
    if (!rolling_) {
        auto batch = original_.step(t);
        if (!p_.all_arrived()) {
            issued_.insert(issued_.end(), batch.begin(), batch.end());
            return batch;
        }
        pending_ = std::move(batch);
    } else {
        // For a forward jump of the input clock, delay all unissued work
        // uniformly. Earlier completions in the fixed prefix only free space.
        if (!pending_.empty() && pending_.front().start + shift_ <= t) {
            shift_ = t + 1 - pending_.front().start;
        }
        if (known_ + 1 < int(p_.requests.size())) {
            append(t);
            if (!p_.all_arrived()) {
                const auto& b = options_.budget;
                improve(t, SearchBudget(std::min(b.limit_ms, 130), b.now));
            }
        }
    }
    if (p_.all_arrived()) {
        improve(t, options_.budget);
        for (auto& l : pending_) l.start += shift_;
        if (rolling_) {
            std::sort(pending_.begin(), pending_.end(), [](const Launch& a, const Launch& b) {
                return cross::Later{}(b, a);
            });
        }
        finished_ = true;
        return std::move(pending_);
    }
    cross::Plan batch;
    while (!pending_.empty() && pending_.front().start + shift_ == t + 1) {
        auto l = pending_.front();
        std::pop_heap(pending_.begin(), pending_.end(), cross::Later{});
        pending_.pop_back();
        l.start += shift_;
        batch.push_back(l);
        issued_.push_back(l);
    }
    return batch;
}

}  // namespace hw40
