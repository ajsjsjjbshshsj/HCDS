#include "p2.hpp"
#include "path_bound.hpp"

#include <algorithm>
#include <functional>
#include <queue>
#include <stdexcept>
#include <tuple>
#include <utility>

namespace hw40 {
namespace {

using Plan = std::vector<Launch>;
using End = std::tuple<int, int, int>;  // inclusive end, request, kernel
using Node = std::pair<int, int>;
using Cost = std::int64_t;

// A completed plan is scored against the same immutable prefix every time.
// A request's last launch need not be its last completion.
struct Score {
    explicit Score(int count) : last(count + 1) {}
    std::vector<int> last;
    int first_wait = 0;

    void add(const Problem& p, const Plan& plan) {
        for (const auto& l : plan) {
            const Request& r = p.requests[l.id];
            const int end = l.start + r.kernels[l.node].duration - 1;
            last[l.id] = std::max(last[l.id], end);
            if (l.node == 1) first_wait = std::max(first_wait, l.start - r.arrival);
        }
    }
    Cost with(const Problem& p, const Plan& suffix) const {
        Score full = *this;
        full.add(p, suffix);
        Cost sum = 0;
        int horizon = 0;
        for (int id = 1; id <= p.count; ++id) {
            sum += full.last[id] - p.requests[id].arrival;
            horizon = std::max(horizon, full.last[id]);
        }
        return sum + horizon + full.first_wait;
    }
};

struct Graph {
    int work = 0;
    int home = 0;
    int outstanding = 0;  // full reservation less completed inputs
    int unstarted = 0;    // work, excluding all scheduled kernels
    PathBound path;
    std::vector<int> critical;
    std::vector<int> degree;
};

// No trial can move an issued launch. Rebuild from issued work, so requests
// internally queued by P1.1 but never started are still free to move.
struct Frontier {
    std::vector<Graph> jobs;
    std::vector<End> running;
    Cost lower = 0;

    bool prepare(const Problem& p, int t, const Plan& prefix, const Score& score,
                 const SearchBudget& budget) {
        jobs.resize(p.count + 1);
        int horizon = 0, wait = std::max(1, score.first_wait);
        for (int i = 1; i <= p.count; ++i) {
            if ((i & 15) == 1 && !budget.available()) return false;
            const auto& r = p.requests[i];
            Graph& job = jobs[i];
            job.path = path_bound(r);
            job.outstanding = r.tensor_sum;
            job.critical.resize(r.kernels.size());
            job.degree.resize(r.kernels.size());
            for (int v = int(r.kernels.size()) - 1; v >= 1; --v) {
                const Kernel& k = r.kernels[v];
                job.degree[v] = k.indegree;
                job.work += k.duration;
                int tail = 0;
                for (const auto& e : k.outputs) tail = std::max(tail, job.critical[e.to]);
                job.critical[v] = k.duration + tail;
            }
            job.unstarted = job.work;
            // A whole request can use only B slots, even with K GPUs.
            const int span = std::max(job.critical[1], (job.work + p.concurrency - 1) / p.concurrency);
            const int earliest = score.last[i] ? r.arrival : t;
            if (!score.last[i]) wait = std::max(wait, t + 1 - r.arrival);
            const int end = std::max(score.last[i], earliest + span);
            lower += end - r.arrival;
            horizon = std::max(horizon, end);
        }
        lower += horizon + wait;
        for (const auto& l : prefix) {
            Graph& job = jobs[l.id];
            const Kernel& k = p.requests[l.id].kernels[l.node];
            job.home = l.gpu;
            job.degree[l.node] = -1;  // already issued
            job.unstarted -= k.duration;
            const int end = l.start + k.duration - 1;
            if (end > t) {
                running.emplace_back(end, l.id, l.node);
            } else {
                job.path.reserve -= job.path.release[l.node];
                job.outstanding -= k.input_size;
                for (const auto& e : k.outputs) --job.degree[e.to];
            }
        }
        return budget.available();
    }
};

enum class Order { Fifo, Short, ShortCritical, Roots };
struct Policy {
    Order order;
    bool paths;
    bool delay_binding;
    P2Mode mode;
};

// First four policies form a matched 2x2 comparison on the same frontier.
const Policy trials[] = {
    {Order::ShortCritical, true, false, P2Mode::Single},
    {Order::Fifo, true, false, P2Mode::Paths},
    {Order::ShortCritical, false, false, P2Mode::Priority},
    {Order::Fifo, false, false, P2Mode::Rebuild},
    {Order::ShortCritical, true, true, P2Mode::Search},
    {Order::Roots, true, false, P2Mode::Search},
    {Order::Short, true, false, P2Mode::Search}
};

struct Device {
    int free = 0;
    int running = 0;
    Cost work = 0;  // unstarted durations + inclusive ends of running kernels
    // Root preference, request work, request id, negative tail, sequence.
    using Key = std::tuple<int, int, int, int, int>;
    using Item = std::pair<Key, Node>;
    std::priority_queue<Item, std::vector<Item>, std::greater<Item>> ready;
};

class Trial {
public:
    Trial(const Problem& p, const Frontier& f, Policy policy)
        : p_(p), jobs_(f.jobs), policy_(policy), cards_(p.capacity.size()),
          home_(p.count + 1), degree_(p.count + 1) {
        for (int g = 1; g < int(cards_.size()); ++g) cards_[g].free = p.capacity[g];
        for (int id = 1; id <= p_.count; ++id) {
            const Graph& job = jobs_[id];
            degree_[id] = job.degree;
            if (job.home) {
                bind(id, job.home);
                for (int v = 1; v < int(job.degree.size()); ++v) {
                    if (job.degree[v] == 0) enqueue(id, v);
                }
            } else {
                waiting_.emplace_back(reservation(id), id);
            }
        }
        std::sort(waiting_.begin(), waiting_.end());
        for (const auto& e : f.running) {
            ends_.push(e);
            auto& card = cards_[home_[std::get<1>(e)]];
            ++card.running;
            card.work += std::get<0>(e);
        }
    }

    bool run(int t, int remaining, const SearchBudget& budget, Plan& out) {
        int rounds = 0;
        out.clear();
        out.reserve(remaining);
        while (int(out.size()) < remaining) {
            if ((rounds++ & 63) == 0 && !budget.available()) return false;
            if (t >= p_.deadline()) return false;
            complete(t);
            while (head_ < waiting_.size()) {
                if ((head_ & 127) == 0 && !budget.available()) return false;
                const int g = choose(t);
                if (!g) break;
                const int id = waiting_[head_++].second;
                bind(id, g);
                enqueue(id, 1);
            }
            // New roots precede simultaneous unlocks in the FIFO control.
            std::sort(unlocked_.begin(), unlocked_.end());
            for (const auto& n : unlocked_) enqueue(n.first, n.second);
            unlocked_.clear();
            for (int g = 1; g < int(cards_.size()); ++g) {
                Device& card = cards_[g];
                while (card.running < p_.concurrency && !card.ready.empty()) {
                    int id, v;
                    std::tie(id, v) = card.ready.top().second;
                    card.ready.pop();
                    ++card.running;
                    card.work += t;
                    ends_.emplace(t + p_.requests[id].kernels[v].duration, id, v);
                    out.push_back({id, v, t + 1, g});
                }
            }
            if (ends_.empty()) return false;
            t = std::get<0>(ends_.top());
        }
        return int(out.size()) == remaining && budget.available();
    }

private:
    int reservation(int id) const {
        return policy_.paths ? jobs_[id].path.reserve : jobs_[id].outstanding;
    }
    void bind(int id, int g) {
        home_[id] = g;
        cards_[g].free -= reservation(id);
        cards_[g].work += jobs_[id].unstarted;
    }
    void enqueue(int id, int v) {
        const bool fifo = policy_.order == Order::Fifo;
        const bool use_tail = policy_.order == Order::ShortCritical || policy_.order == Order::Roots;
        const Graph& job = jobs_[id];
        const Device::Key key(policy_.order == Order::Roots && v != 1,
                              fifo ? 0 : job.work, fifo ? 0 : id,
                              use_tail ? -job.critical[v] : 0, sequence_++);
        cards_[home_[id]].ready.emplace(key, Node(id, v));
    }

    int choose(int t) const {
        // All arrivals are now known. Keep a unique feasible card available
        // for the largest waiting request that currently fits (P1.1 rule).
        int largest = -1, second = -1;
        for (int g = 1; g < int(cards_.size()); ++g) {
            const int space = cards_[g].free;
            if (space > largest) {
                second = largest;
                largest = space;
            } else second = std::max(second, space);
        }
        const int size = waiting_[head_].first;
        if (largest < size) return 0;
        int keep = 0;
        if (largest > second) {
            const auto it = std::upper_bound(waiting_.begin() + head_, waiting_.end(),
                                             std::make_pair(largest, p_.count));
            const int demand = (it - 1)->first;
            if (demand > size && demand > second) keep = demand;
        }
        int best = 0;
        std::tuple<bool, bool, Cost, int> best_key;
        for (int g = 1; g < int(cards_.size()); ++g) {
            const auto& card = cards_[g];
            if (card.free < size) continue;
            const bool queues = card.running + int(card.ready.size()) >= p_.concurrency;
            if (policy_.delay_binding && queues) continue;
            const auto key = std::make_tuple(card.free == largest && card.free - size < keep,
                                              queues, card.work - Cost(t) * card.running, -g);
            if (!best || key < best_key) {
                best = g;
                best_key = key;
            }
        }
        return best;
    }

    void complete(int t) {
        while (!ends_.empty() && std::get<0>(ends_.top()) <= t) {
            int end, id, v;
            std::tie(end, id, v) = ends_.top();
            ends_.pop();
            Device& card = cards_[home_[id]];
            --card.running;
            card.work -= end;
            const Kernel& k = p_.requests[id].kernels[v];
            card.free += policy_.paths ? jobs_[id].path.release[v] : k.input_size;
            for (const auto& e : k.outputs) {
                if (--degree_[id][e.to] == 0) unlocked_.emplace_back(id, e.to);
            }
        }
    }

    const Problem& p_;
    const std::vector<Graph>& jobs_;
    Policy policy_;
    std::vector<Device> cards_;
    std::vector<int> home_;
    std::vector<std::vector<int>> degree_;
    std::vector<Node> waiting_, unlocked_;
    std::priority_queue<End, std::vector<End>, std::greater<End>> ends_;
    std::size_t head_ = 0;
    int sequence_ = 0;
};

}  // namespace

P2::P2(const Problem& p, P2Options options) : p_(p), options_(options), original_(p) {}

std::vector<Launch> P2::step(int t) {
    if (!p_.all_arrived() || t < p_.requests.back().arrival) {
        Plan batch = original_.step(t);
        committed_.insert(committed_.end(), batch.begin(), batch.end());
        return batch;
    }

    // Finish the unmodified P1.1 plan first. Trials below see only decisions
    // actually sent before this round, never the provisional P1.1 suffix.
    Plan best = original_.step(t);
    const int remaining = p_.kernel_count - int(committed_.size());
    best.reserve(remaining);
    int now = t;
    while (!original_.done()) {
        const int next = original_.next_change(now);
#ifdef HW40_P4
        // The wire entry validates the launch count before the last reply.
        if (next <= now || next >= p_.deadline()) return {};
#else
        if (next <= now || next >= p_.deadline()) throw std::logic_error("P1.1 stalled");
#endif
        now = next;
        const Plan batch = original_.step(now);
        best.insert(best.end(), batch.begin(), batch.end());
    }
    const auto mode = options_.mode;
    Score score(p_.count);
    score.add(p_, committed_);
    stats_.baseline = stats_.chosen = score.with(p_, best);
    if (mode == P2Mode::Baseline) return best;
    const auto& budget = options_.budget;
    Frontier start;
    if (!budget.available() || !start.prepare(p_, t, committed_, score, budget)) {
        stats_.cutoff = true;
        return best;
    }
    Plan candidate;
    for (const auto& policy : trials) {
        if (mode == P2Mode::Search && stats_.chosen == start.lower) {
            stats_.at_bound = true;
            break;
        }
        if (mode != P2Mode::Search && mode != policy.mode) continue;
        if (!budget.available()) {
            stats_.cutoff = true;
            break;
        }
        ++stats_.attempted;
        Trial trial(p_, start, policy);
        if (!trial.run(t, remaining, budget, candidate)) {
            stats_.cutoff = true;
            break;
        }
        ++stats_.completed;
        const Cost value = score.with(p_, candidate);
        // Only local ablations deliberately force a single policy.
        if (mode != P2Mode::Search || value < stats_.chosen) {
            stats_.chosen = value;
            best.swap(candidate);
        }
        if (mode != P2Mode::Search) break;
    }
    return best;
}

}  // namespace hw40
