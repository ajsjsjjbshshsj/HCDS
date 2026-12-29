#include "problem.hpp"

#include <istream>
#include <ostream>
#include <stdexcept>
#include <string>
#include <utility>

namespace hw40 {
namespace {

int bounded(std::istream& in, int low, int high, const char* field) {
    // Nonnegative decimal fields only. Stop at the separator, without reading
    // beyond this line: a live judge will not send the next round until flush.
    auto* buffer = in.rdbuf();
    int ch = buffer->sgetc();
    while (ch == ' ' || ch == '\n' || ch == '\r' || ch == '\t') ch = buffer->snextc();
    if (ch >= '0' && ch <= '9') {
        int value = 0;
        do {
            value = value * 10 + (ch - '0');  // every field is bounded by 4,000,000
            if (value > high) break;
            ch = buffer->snextc();
        } while (ch >= '0' && ch <= '9');
        if (value >= low && value <= high &&
            (ch == ' ' || ch == '\n' || ch == '\r' || ch == '\t' ||
             ch == std::char_traits<char>::eof())) return value;
    }
    throw std::runtime_error(std::string("missing or out-of-range ") + field);
}

}  // namespace

Problem read_header(std::istream& in) {
    Problem p;
    p.count = bounded(in, 1, 2000, "N");
    const int k = bounded(in, 1, 64, "K");
    p.concurrency = bounded(in, 1, 128, "B");
    p.capacity.resize(k + 1);
    for (int g = 1; g <= k; ++g) {
        p.capacity[g] = bounded(in, 1, 2000000, "GPU capacity");
        if (g > 1 && p.capacity[g] > p.capacity[g - 1]) {
            throw std::runtime_error("GPU capacities must be non-increasing");
        }
    }
    return p;
}

static void read_arrivals(std::istream& in, Problem& p, int t, int count) {
    if (t < 0 || t > 4000000 || (count > 0 && t > 500000) ||
        count < 0 || count > p.count + 1 - int(p.requests.size())) {
        throw std::runtime_error("invalid arrival time or request count");
    }
    for (int i = 0; i < count; ++i) {
        const int id = bounded(in, 1, p.count, "request ID");
        if (id != int(p.requests.size())) {
            throw std::runtime_error("request IDs must appear in ascending order from 1");
        }
        const int n = bounded(in, 1, 500, "kernel count");
        const int edges = bounded(in, 0, 1000, "edge count");
        p.kernel_count += n;
        if (p.kernel_count > 32000) {
            throw std::runtime_error("more than 32000 kernels");
        }

        Request r;
        r.arrival = t;
        r.kernels.resize(n + 1);
        for (int v = 1; v <= n; ++v) {
            r.kernels[v].duration = bounded(in, 1, 10000, "duration");
            p.total_duration += r.kernels[v].duration;
        }
        if (p.total_duration + t > 4000000) {
            throw std::runtime_error("t_max exceeds 4000000");
        }
        for (int e = 0; e < edges; ++e) {
            // u < v gives a topological order and rules out self-loops and cycles.
            const int u = bounded(in, 1, n, "edge source");
            const int v = bounded(in, u + 1, n, "edge target (u < v required)");
            const int size = bounded(in, 0, 10000, "tensor size");
            r.kernels[u].outputs.push_back({v, size});
            ++r.kernels[v].indegree;
            r.kernels[v].input_size += size;
            r.tensor_sum += size;
        }
        if (r.tensor_sum > p.capacity[1]) {
            throw std::runtime_error("request tensor sum exceeds M1");
        }
        for (int v = 2; v <= n; ++v) {
            if (r.kernels[v].indegree == 0) {
                throw std::runtime_error("expected exactly one input kernel");
            }
        }
        p.requests.push_back(std::move(r));
    }
}

void read_round(std::istream& in, Problem& p, int t) {
    bounded(in, t, t, "consecutive round number");
    const int count = bounded(in, 0, p.count, "arrival count");
    read_arrivals(in, p, t, count);
}

Problem read_case(std::istream& in) {
    Problem p = read_header(in);
    int previous = -1;
    while (in >> std::ws && !in.eof()) {
        const int t = bounded(in, previous + 1, 4000000, "increasing time step");
        const int count = bounded(in, 0, p.count, "arrival count");
        read_arrivals(in, p, t, count);
        previous = t;
    }
    if (!p.all_arrived() || previous > p.deadline()) {
        throw std::runtime_error("incomplete case or time step past t_max");
    }
    return p;
}

void write_header(std::ostream& out, const Problem& p) {
    out << p.count << ' ' << p.capacity.size() - 1 << ' ' << p.concurrency << '\n';
    for (int g = 1; g < int(p.capacity.size()); ++g) {
        if (g > 1) out << ' ';
        out << p.capacity[g];
    }
    out << '\n';
}

void write_round(std::ostream& out, const Problem& p, int t, int& next_id) {
    const int first = next_id;
    while (next_id <= p.count && p.requests[next_id].arrival == t) ++next_id;
    out << t << ' ' << next_id - first << '\n';
    for (int id = first; id < next_id; ++id) {
        const auto& nodes = p.requests[id].kernels;
        int edges = 0;
        for (const auto& node : nodes) edges += int(node.outputs.size());
        out << id << ' ' << nodes.size() - 1 << ' ' << edges << '\n';
        for (int v = 1; v < int(nodes.size()); ++v) {
            if (v > 1) out << ' ';
            out << nodes[v].duration;
        }
        out << '\n';
        for (int u = 1; u < int(nodes.size()); ++u) {
            for (const auto& edge : nodes[u].outputs) {
                out << u << ' ' << edge.to << ' ' << edge.size << '\n';
            }
        }
    }
    out.flush();
}

void write_decisions(std::ostream& out, const std::vector<Launch>& launches) {
    if (launches.empty()) {
        out.write("0\n", 2).flush();
        return;
    }
    out << launches.size() << '\n';
    for (const Launch& l : launches) {
        out << l.id << ' ' << l.node << ' ' << l.start << ' ' << l.gpu << '\n';
    }
    out.flush();
}

}  // namespace hw40
