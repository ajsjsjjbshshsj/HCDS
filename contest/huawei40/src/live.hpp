#pragma once

#include "problem.hpp"

#include <cerrno>
#include <charconv>
#include <istream>
#include <limits>
#include <stdexcept>
#include <streambuf>
#include <string>

#ifdef _WIN32
#include <io.h>
#else
#include <unistd.h>
#endif

namespace hw40 {

// A streambuf lets the existing checked integer parser consume a short pipe
// read immediately. Waiting for a full block would stall a lockstep peer.
class RoundBuffer final : public std::streambuf {
    char data_[32768];

    int_type underflow() override {
        for (;;) {
#ifdef _WIN32
            const auto n = ::_read(0, data_, static_cast<unsigned>(sizeof data_));
#else
            const auto n = ::read(0, data_, sizeof data_);
#endif
            if (n < 0 && errno == EINTR) continue;
            if (n < 0) throw std::runtime_error("input read failed");
            if (n == 0) return traits_type::eof();
            setg(data_, data_, data_ + n);
            return traits_type::to_int_type(*gptr());
        }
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
#endif
            if (n < 0 && errno == EINTR) continue;
            if (n <= 0) throw std::runtime_error("reply write failed");
            data += n;
            size -= n;
        }
    }

    void add(int number, char separator) {
        char digits[16];
        const auto end = std::to_chars(digits, digits + sizeof digits, number).ptr;
        buffer_.append(digits, end);
        buffer_.push_back(separator);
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

// Both the P0 scheduling control and P1 use the same protocol. Before the
// last arrival a quiet round still consumes exactly one input and one reply.
template<class Scheduler, class Option>
int play(Option option) {
    RoundBuffer buffer;
    std::istream input(&buffer);
    Problem p = read_header(input);
    Scheduler scheduler(p, option);
    RoundWriter output;
    constexpr int no_event = std::numeric_limits<int>::max();
    int next_event = no_event;
    for (int t = 0; ; ++t) {
        const auto before = p.requests.size();
        read_round(input, p, t);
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
