#pragma once

#include "problem.hpp"

#include <cerrno>
#include <cstring>
#include <istream>
#include <limits>
#include <stdexcept>
#include <streambuf>
#include <string>

#ifdef _WIN32
#include <io.h>
#else
#include <poll.h>
#include <unistd.h>
#endif

namespace hw40 {

#ifndef _WIN32
// Normal blocking pipes never enter poll. Some launchers pass nonblocking
// descriptors, where a temporarily empty/full pipe does not mean EOF.
inline void wait_for_pipe(int fd, short events) {
    pollfd pipe = {fd, events, 0};
    while (::poll(&pipe, 1, -1) < 0) {
        if (errno != EINTR) throw std::runtime_error("pipe wait failed");
    }
    if (pipe.revents & POLLNVAL) throw std::runtime_error("bad pipe descriptor");
    // HUP may still have buffered input. Let read/write report EOF or error.
}
#endif

// A streambuf lets the existing checked integer parser consume a short pipe
// read immediately. Waiting for a full block would stall a lockstep peer.
class RoundBuffer final : public std::streambuf {
    char data_[32768];

    bool refill(int keep) {
        if (keep) std::memmove(data_, gptr(), keep);
        for (;;) {
#ifdef _WIN32
            const auto n = ::_read(0, data_ + keep, static_cast<unsigned>(sizeof data_ - keep));
#else
            const auto n = ::read(0, data_ + keep, sizeof data_ - keep);
            if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) {
                wait_for_pipe(0, POLLIN);
                continue;
            }
#endif
            if (n < 0 && errno == EINTR) continue;
            if (n < 0) throw std::runtime_error("input read failed");
            setg(data_, data_, data_ + keep + n);
            return n != 0;
        }
    }

    int_type underflow() override {
        return refill(0) ? traits_type::to_int_type(*gptr()) : traits_type::eof();
    }

public:
    // Inspect only the timestamp and the canonical empty suffix. For any
    // other form leave the full line available to the checked P0 parser.
    int receive(std::istream& in, Problem& p, int earliest) {
        int c = sgetc();
        while (c == '\n' || c == '\r' || c == ' ' || c == '\t') c = snextc();
        int t = 0, len = 0;
        while (c >= '0' && c <= '9') {
            t = 10 * t + c - '0';
            ++len;
            if (t > 500000 || len > 16) throw std::runtime_error("bad timestamp");
            if (gptr() + len == egptr() && !refill(len)) {
                throw std::runtime_error("incomplete timestamp");
            }
            c = gptr()[len];
        }
        if (!len || t < earliest) throw std::runtime_error("expected increasing time");
        const auto tail = gptr() + len;
        if (egptr() - tail >= 3 && tail[0] == ' ' && tail[1] == '0' && tail[2] == '\n') {
            gbump(len + 3);
        } else {
            read_round(in, p, t);
        }
        return t;
    }
};

class RoundWriter {
    std::string buffer_;

    // No user-space output buffer remains after send. The other end can
    // immediately read even a two-byte empty response.
    static void send(const char* data, std::size_t size) {
        while (size > 0) {
#ifdef _WIN32
            const auto n = ::_write(1, data, static_cast<unsigned>(size));
#else
            const auto n = ::write(1, data, size);
            if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) {
                wait_for_pipe(1, POLLOUT);
                continue;
            }
#endif
            if (n < 0 && errno == EINTR) continue;
            if (n <= 0) throw std::runtime_error("reply write failed");
            data += n;
            size -= n;
        }
    }

    void add(int number, char separator) {
        char digits[16];
        char* end = digits + sizeof digits;
        char* pos = end;
        *--pos = separator;
        // All protocol fields are nonnegative and fit in a signed int.
        do {
            *--pos = char('0' + number % 10);
            number /= 10;
        } while (number);
        buffer_.append(pos, static_cast<std::size_t>(end - pos));
    }

public:
    static void idle() { send("0\n", 2); }

    void reply(const std::vector<Launch>& batch) {
        if (batch.empty()) return idle();
        buffer_.clear();
        buffer_.reserve(8 + 28 * batch.size());
        add(int(batch.size()), '\n');
        for (const auto& l : batch) {
            add(l.id, ' ');
            add(l.node, ' ');
            add(l.start, ' ');
            add(l.gpu, '\n');
        }
        send(buffer_.data(), buffer_.size());
    }
};

enum class Ticks { Consecutive, Increasing };

// Both the P0 scheduling control and P1 use the same protocol. Before the
// last arrival a quiet round still consumes exactly one input and one reply.
template<class Scheduler, class Option>
int play(Option option, Ticks ticks = Ticks::Consecutive) {
    RoundBuffer buffer;
    std::istream input(&buffer);
    Problem p = read_header(input);
    p.requests.reserve(p.count + 1);
    Scheduler scheduler(p, option);
    RoundWriter output;
    constexpr int no_event = std::numeric_limits<int>::max();
    int next_event = no_event;
    int earliest = 0;
    for (;;) {
        const auto before = p.requests.size();
        const int t = buffer.receive(input, p, earliest);
        if (ticks == Ticks::Consecutive && t != earliest) {
            throw std::runtime_error("expected consecutive time");
        }
        earliest = t + 1;
        if (before == p.requests.size() && t < next_event) {
            RoundWriter::idle();
            continue;
        }
        auto batch = scheduler.step(t);
        if (!p.all_arrived()) {
            output.reply(batch);
            next_event = scheduler.next_change(t);
            if (next_event <= t) next_event = no_event;
            continue;
        }

        // No new graph can affect future choices. Announce the entire tail now.
        batch.reserve(p.kernel_count);
        int now = t;
        while (!scheduler.done()) {
            const int next = scheduler.next_change(now);
            if (next <= now || next >= p.deadline()) {
                throw std::logic_error("no legal next event");
            }
            now = next;
            const auto extra = scheduler.step(now);
            batch.insert(batch.end(), extra.begin(), extra.end());
        }
        output.reply(batch);
        return 0;
    }
}

}  // namespace hw40
