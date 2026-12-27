#include "balanced.hpp"

#include <algorithm>
#include <cerrno>
#include <cstdio>
#include <limits>
#include <stdexcept>
#include <utility>
#include <vector>

#ifdef _WIN32
#include <io.h>
#else
#include <poll.h>
#include <unistd.h>
#endif

namespace hw40 {
namespace {

// Only wait on nonblocking descriptors after a failed read/write. The normal
// blocking path needs no extra system call, including on a quiet round.
bool retry(int fd) {
    if (errno == EINTR) return true;
#ifndef _WIN32
    if (errno == EAGAIN || errno == EWOULDBLOCK) {
        pollfd event{fd, static_cast<short>(fd ? POLLOUT : POLLIN), 0};
        int result;
        do {
            result = ::poll(&event, 1, -1);
        } while (result < 0 && errno == EINTR);
        return result > 0 && !(event.revents & POLLNVAL);
    }
#else
    (void)fd;
#endif
    return false;
}

class Input {
    std::vector<unsigned char> bytes_;
    std::size_t cursor_ = 0;
    std::size_t end_ = 0;

    int next() {
        if (cursor_ == end_) {
            for (;;) {
#ifdef _WIN32
                const int n = ::_read(0, bytes_.data(), static_cast<unsigned>(bytes_.size()));
#else
                const auto n = ::read(0, bytes_.data(), bytes_.size());
#endif
                if (n < 0 && retry(0)) continue;
                if (n < 0) throw std::runtime_error("input read failed");
                if (!n) return -1;
                cursor_ = 0;
                end_ = static_cast<std::size_t>(n);
                break; // a short read can contain the entire current turn
            }
        }
        return bytes_[cursor_++];
    }

public:
    Input() : bytes_(65536) {}

    // Consume exactly one delimiter after the number. Asking for the first
    // nonblank of the next field here could deadlock on the last field.
    int number(int low, int high) {
        int ch = next();
        while (ch >= 0 && ch <= 32) ch = next();
        if (ch < '0' || ch > '9') throw std::runtime_error("expected decimal input");
        int value = 0;
        do {
            value = value * 10 + ch - '0'; // all caps are at most 4,000,000
            if (value > high) throw std::runtime_error("integer above limit");
            ch = next();
        } while (ch >= '0' && ch <= '9');
        if (value < low || ch > 32) throw std::runtime_error("invalid field");
        return value;
    }

    void header(Problem& p) {
        p.count = number(1, 2000);
        const int cards = number(1, 64);
        p.concurrency = number(1, 128);
        p.capacity.resize(cards + 1);
        int limit = 2000000;
        for (int g = 1; g <= cards; ++g) {
            limit = number(1, limit);
            p.capacity[g] = limit;
        }
        p.requests.reserve(p.count + 1);
    }

    void arrivals(Problem& p, int time, int count) {
        for (int j = 0; j < count; ++j) {
            const int id = int(p.requests.size());
            number(id, id);
            const int nodes = number(1, std::min(500, 32000 - p.kernel_count));
            const int edges = number(0, 1000);
            p.kernel_count += nodes;
            p.requests.emplace_back();
            Request& request = p.requests.back();
            request.arrival = time;
            request.kernels.resize(nodes + 1);
            for (int v = 1; v <= nodes; ++v) {
                const int d = number(1, 10000);
                request.kernels[v].duration = d;
                p.total_duration += d;
            }
            if (time + p.total_duration > 4000000) throw std::runtime_error("bad deadline");
            for (int e = 0; e < edges; ++e) {
                const int from = number(1, nodes);
                const int to = number(from + 1, nodes);
                const int size = number(0, 10000);
                request.kernels[from].outputs.push_back({to, size});
                ++request.kernels[to].indegree;
                request.kernels[to].input_size += size;
                request.tensor_sum += size;
            }
            if (request.tensor_sum > p.capacity[1]) throw std::runtime_error("oversized graph");
            for (int v = 2; v <= nodes; ++v) {
                if (!request.kernels[v].indegree) throw std::runtime_error("extra root");
            }
        }
    }
};

class Output {
    std::vector<char> bytes_;

    static void send(const char* first, std::size_t length) {
        while (length) {
#ifdef _WIN32
            const int n = ::_write(1, first, static_cast<unsigned>(length));
#else
            const auto n = ::write(1, first, length);
#endif
            if (n < 0 && retry(1)) continue;
            if (n <= 0) throw std::runtime_error("reply write failed");
            first += n;
            length -= static_cast<std::size_t>(n);
        }
    }

    void append(int value, char delimiter) {
        char digits[12];
        char* pos = digits + sizeof digits;
        *--pos = delimiter;
        do {
            *--pos = static_cast<char>('0' + value % 10);
            value /= 10;
        } while (value);
        bytes_.insert(bytes_.end(), pos, digits + sizeof digits);
    }

public:
    static void idle() { send("0\n", 2); }

    void write(const std::vector<Launch>& batch) {
        if (batch.empty()) return idle();
        bytes_.clear();
        // At most 4+3+7+2 digits per decision and four delimiters.
        bytes_.reserve(8 + 20 * batch.size());
        append(int(batch.size()), '\n');
        for (const auto& l : batch) {
            append(l.id, ' ');
            append(l.node, ' ');
            append(l.start, ' ');
            append(l.gpu, '\n');
        }
        send(bytes_.data(), bytes_.size());
    }
};

void interact() {
    Input input;
    Output output;
    Problem p;
    input.header(p);
    Balanced scheduler(p);
    int earliest = 0;
    int event = std::numeric_limits<int>::max();
    for (;;) {
        const int t = input.number(earliest, 500000);
        earliest = t + 1;
        const int added = input.number(0, p.count + 1 - int(p.requests.size()));
        if (!added && t < event) {
            Output::idle();
            continue;
        }
        input.arrivals(p, t, added);
        auto reply = scheduler.step(t);
        if (!p.all_arrived()) {
            output.write(reply);
            event = scheduler.next_change(t);
            continue;
        }

        // No search or wall-clock checks. With every request visible the P1.1
        // scheduler can advance by completion events and send the tail once.
        reply.reserve(p.kernel_count);
        int now = t;
        while (!scheduler.done()) {
            const int next = scheduler.next_change(now);
            if (next <= now || next >= p.deadline()) throw std::logic_error("no legal completion");
            now = next;
            const auto extra = scheduler.step(now);
            reply.insert(reply.end(), extra.begin(), extra.end());
        }
        output.write(reply);
        return;
    }
}

}  // namespace
}  // namespace hw40

int main() {
    try {
        hw40::interact();
        return 0;
    } catch (const std::exception& error) {
        std::fprintf(stderr, "hw40: %s\n", error.what());
        return 1;
    }
}
