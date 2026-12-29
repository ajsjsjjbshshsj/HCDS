#include "judge.hpp"

#include <algorithm>
#include <istream>
#include <limits>
#include <map>
#include <sstream>
#include <string>
#include <utility>

namespace hw40 {
namespace {

struct Changes {
    std::int64_t allocate = 0;
    std::int64_t release = 0;
    int starts = 0;
    int stops = 0;
};

std::string at(int t) {
    return "t=" + std::to_string(t) + ": ";
}

std::string line(std::istream& in, int t) {
    std::string text;
    if (!std::getline(in, text)) throw InvalidAnswer(at(t) + "missing reply or launch");
    if (in.eof()) throw InvalidAnswer(at(t) + "missing final newline");
    return text;
}

}  // namespace

std::vector<Launch> read_reply(std::istream& in, int t, int max_count) {
    const auto header = line(in, t);
    if (header == "0" || header == "0\r") return {};
    int count;
    std::string extra;
    std::istringstream first(header);
    if (!(first >> count) || count < 0 || count > max_count || first >> extra) {
        throw InvalidAnswer(at(t) + "invalid launch count");
    }
    std::vector<Launch> result;
    for (int i = 0; i < count; ++i) {
        std::istringstream row(line(in, t));
        Launch l{};
        if (!(row >> l.id >> l.node >> l.start >> l.gpu) || row >> extra) {
            throw InvalidAnswer(at(t) + "expected id v S k on one line");
        }
        result.push_back(l);
    }
    return result;
}

void check_end(std::istream& in) {
    in >> std::ws;
    if (!in.eof()) throw InvalidAnswer("extra output after last decision");
}

double score(std::int64_t cost, std::int64_t reference) {
    if (reference <= 0) throw std::invalid_argument("invalid reference cost");
    return std::max(2.0 - double(cost) / double(reference), 0.0);
}

Schedule::Schedule(const Problem& p) : p_(p), plan_(p.count + 1) {
    if (!p.all_arrived()) throw std::invalid_argument("judge needs a complete case");
    for (int id = 1; id <= p.count; ++id) {
        plan_[id].resize(p.requests[id].kernels.size());
    }
}

void Schedule::submit(int round, const Launch& l) {
    if (l.id < 1 || l.id > p_.count || p_.requests[l.id].arrival > round) {
        throw InvalidAnswer(at(round) + "unknown or not yet arrived request");
    }
    if (l.node < 1 || l.node >= int(plan_[l.id].size()) ||
        l.gpu < 1 || l.gpu >= int(p_.capacity.size())) {
        throw InvalidAnswer(at(round) + "invalid kernel or GPU");
    }
    if (l.start <= round || l.start > p_.deadline()) {
        throw InvalidAnswer(at(round) + "expected t < S <= t_max");
    }
    auto& slot = plan_[l.id][l.node];
    if (slot.start != 0) throw InvalidAnswer(at(round) + "duplicate kernel");
    slot = l;
    ++submitted_;
}

Metrics Schedule::evaluate() const {
    if (!done()) throw InvalidAnswer("missing kernels at t_max");

    Metrics m;
    std::map<std::pair<int, int>, Changes> events;
    for (int id = 1; id <= p_.count; ++id) {
        const auto& request = p_.requests[id];
        const auto& kernels = request.kernels;
        const auto& plan = plan_[id];
        int first = std::numeric_limits<int>::max();
        int last = 0;
        for (int u = 1; u < int(kernels.size()); ++u) {
            const Launch& src = plan[u];
            const int end = src.start + kernels[u].duration - 1;
            first = std::min(first, src.start);
            last = std::max(last, end);
            auto& begin = events[{src.start, src.gpu}];
            ++begin.starts;
            ++events[{end, src.gpu}].stops;

            for (const auto& edge : kernels[u].outputs) {
                const Launch& dst = plan[edge.to];
                if (end >= dst.start) {
                    throw InvalidAnswer("dependency violated in request " + std::to_string(id) +
                        ": " + std::to_string(u) + " -> " + std::to_string(edge.to));
                }
                // The output buffer becomes the live tensor. On the same device it
                // also becomes the input buffer, with no second allocation.
                begin.allocate += edge.size;
                if (src.gpu != dst.gpu) {
                    events[{dst.start, dst.gpu}].allocate += edge.size;
                    events[{dst.start, src.gpu}].release += edge.size;
                }
                const int consumed = dst.start + kernels[edge.to].duration - 1;
                events[{consumed, dst.gpu}].release += edge.size;
            }
        }
        m.latency += last - request.arrival;
        m.last = std::max(m.last, last);
        m.first_wait = std::max(m.first_wait, first - request.arrival);
    }

    std::vector<std::int64_t> used(p_.capacity.size());
    std::vector<int> active(p_.capacity.size());
    m.peak_memory.resize(p_.capacity.size());
    m.peak_concurrency.resize(p_.capacity.size());
    for (const auto& [key, change] : events) {
        const auto [time, g] = key;
        // No release at this time may fund an allocation at this time.
        used[g] += change.allocate;
        active[g] += change.starts;
        if (used[g] > p_.capacity[g]) {
            throw InvalidAnswer(at(time) + "GPU " + std::to_string(g) + " memory " +
                std::to_string(used[g]) + " > " + std::to_string(p_.capacity[g]));
        }
        if (active[g] > p_.concurrency) {
            throw InvalidAnswer(at(time) + "GPU " + std::to_string(g) + " concurrency " +
                std::to_string(active[g]) + " > " + std::to_string(p_.concurrency));
        }
        m.peak_memory[g] = std::max(m.peak_memory[g], int(used[g]));
        m.peak_concurrency[g] = std::max(m.peak_concurrency[g], active[g]);
        used[g] -= change.release;
        active[g] -= change.stops;
    }
    return m;
}

}  // namespace hw40
