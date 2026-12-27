#include "balanced.hpp"
#ifdef HW40_P4
#include "p4.hpp"
#endif

#include <algorithm>
#include <cerrno>
#include <climits>
#include <cstdio>
#include <string>
#include <vector>

#ifdef _WIN32
#include <io.h>
#else
#include <poll.h>
#include <unistd.h>
#endif

namespace hw40 {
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

// Keep EOF distinct from a bad token. Only the header and a round boundary
// can accept a stop indication. Missing fields inside a graph are errors.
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

bool send_bytes(const char* data, std::size_t length) {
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

void append(std::string& text, int value, char separator) {
    char digits[12];
    char* end = digits + sizeof digits;
    char* first = end;
    *--first = separator;
    do {
        *--first = char('0' + value % 10);
        value /= 10;
    } while (value);
    text.append(first, std::size_t(end - first));
}

bool reply(std::string& text, const std::vector<Launch>& batch) {
    if (batch.empty()) return send_bytes("0\n", 2);
    text.clear();
    text.reserve(12 + 24 * batch.size());
    append(text, int(batch.size()), '\n');
    for (const auto& item : batch) {
        append(text, item.id, ' ');
        append(text, item.node, ' ');
        append(text, item.start, ' ');
        append(text, item.gpu, '\n');
    }
    return send_bytes(text.data(), text.size());
}

// Only reached outside the PDF guarantee sum(tensors) <= M1. In numerical
// topological order, reserve all outputs before freeing this node's inputs.
// Represent that serial order to Balanced, holding the peak until the end.
bool serial_reservation(Request& request, int largest) {
    auto& nodes = request.kernels;
    int live = 0, peak = 0;
    for (std::size_t v = 1; v < nodes.size(); ++v) {
        for (const auto& edge : nodes[v].outputs) live += edge.size;
        peak = std::max(peak, live);
        live -= nodes[v].input_size;
    }
    if (peak > largest) return false;
    request.tensor_sum = peak;
    for (std::size_t v = 1; v < nodes.size(); ++v) {
        nodes[v].outputs.clear();
        nodes[v].indegree = int(v > 1);
        nodes[v].input_size = 0;
        if (v + 1 < nodes.size()) nodes[v].outputs.push_back({int(v + 1), 0});
    }
    nodes.back().input_size = peak;
    return true;
}

// The local judge still enforces the problem statement. This alternative
// entry point checks indexing, allocation budgets and arithmetic separately.
const int max_nodes = 131072;
const int max_edges = 4000000;
const int max_time = INT_MAX - 1;  // INT_MAX is Balanced's no-event sentinel

bool read_request(Reader& input, Problem& p, int t, int largest, int& edge_budget) {
    if (input.number() != int(p.requests.size())) return false;
    const int n = input.number();
    const int edges = input.number();
    if (n <= 0 || n > max_nodes - p.kernel_count || edges < 0 || edges > edge_budget)
        return false;
    edge_budget -= edges;
    p.kernel_count += n;
    p.requests.emplace_back();
    Request& r = p.requests.back();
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
        if (u <= 0 || u >= v || v > n || size < 0 || size > INT_MAX - r.tensor_sum)
            return false;
        r.kernels[u].outputs.push_back({v, size});
        ++r.kernels[v].indegree;
        r.kernels[v].input_size += size;
        r.tensor_sum += size;
    }
    for (int v = 2; v <= n; ++v) {
        if (!r.kernels[v].indegree) return false;
    }
    return r.tensor_sum <= largest || serial_reservation(r, largest);
}

const char* interact() {
    Reader input;
    Problem p;
    p.count = input.number(true);
    if (p.count == 0 || p.count == -1) return nullptr;
    if (p.count < 0 || p.count > max_nodes) return "bad task count";
    const int cards = input.number();
    if (cards < 1 || cards > 256) return "bad GPU count";
    p.concurrency = input.number();
    if (p.concurrency <= 0) return "bad concurrency";
    p.capacity.resize(cards + 1);
    int largest = 0;
    for (int g = 1; g <= cards; ++g) {
        p.capacity[g] = input.number();
        if (p.capacity[g] <= 0) return "bad capacity";
        largest = std::max(largest, p.capacity[g]);
    }
    p.requests.reserve(p.count + 1);
#ifdef HW40_P4
    P4 scheduler(p);
    int sent = 0;
#else
    Balanced scheduler(p);
#endif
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
            if (!read_request(input, p, t, largest, edge_budget)) return "invalid or incomplete graph";
        }
        auto batch = scheduler.step(t);
        if (p.all_arrived()) {
            batch.reserve(p.kernel_count);
            int now = t;
            while (!scheduler.done()) {
                const int next = scheduler.next_change(now);
                if (next <= now || next >= p.deadline()) return "no progress";
                now = next;
                const auto tail = scheduler.step(now);
                batch.insert(batch.end(), tail.begin(), tail.end());
            }
        } else {
            event = scheduler.next_change(t);
        }
#ifdef HW40_P4
        sent += int(batch.size());
        if (sent > p.kernel_count || (p.all_arrived() && sent != p.kernel_count))
            return "incomplete schedule";
#endif
        if (!reply(text, batch)) return "reply failed";
        if (p.all_arrived()) return nullptr;
    }
}

}  // namespace
}  // namespace hw40

int main() {
    const char* error = hw40::interact();
    if (!error) return 0;
    std::fprintf(stderr, "hw40: %s\n", error);
    return 1;
}
