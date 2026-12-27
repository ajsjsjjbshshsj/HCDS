#include "baseline.hpp"
#include "judge.hpp"

#include <cstdint>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string>

namespace {
using namespace hw40;

void check(bool condition, const std::string& what) {
    if (!condition) throw std::runtime_error(what);
}

template<class Exception, class F>
void reject(const std::string& why, F action) {
    try {
        action();
    } catch (const Exception& e) {
        check(std::string(e.what()).find(why) != std::string::npos, e.what());
        return;
    }
    throw std::runtime_error("expected rejection: " + why);
}

Problem parse(const std::string& text) {
    std::istringstream in(text);
    return read_case(in);
}

void input() {
    reject<std::runtime_error>("non-increasing", [] { parse("1 2 1 2 3"); });
    reject<std::runtime_error>("u < v", [] { parse("1 1 1 4 0 1 1 2 1 1 1 2 1 3"); });
    reject<std::runtime_error>("one input", [] { parse("1 1 1 4 0 1 1 2 0 1 1"); });
    reject<std::runtime_error>("M1", [] { parse("1 1 1 2 0 1 1 2 1 1 1 1 2 3"); });
    reject<std::runtime_error>("duration", [] { parse("1 1 1 2 0 1 1 1 0 100000000000"); });
    reject<std::runtime_error>("ascending", [] { parse("2 1 1 1 0 1 2 1 0 1"); });
    reject<std::runtime_error>("incomplete", [] { parse("2 1 1 2 0 1 1 1 0 3"); });
    reject<std::runtime_error>("increasing time", [] { parse("1 1 1 1 0 0 0 0"); });
}

void protocol() {
    const auto p = parse("1 1 1 2 1 1 1 2 1 2 1 1 2 2");
    Schedule plan(p);
    reject<InvalidAnswer>("arrived", [&] { plan.submit(0, {1,1,2,1}); });
    reject<InvalidAnswer>("kernel", [&] { plan.submit(1, {1,3,2,1}); });
    reject<InvalidAnswer>("GPU", [&] { plan.submit(1, {1,1,2,0}); });
    reject<InvalidAnswer>("t < S", [&] { plan.submit(1, {1,1,1,1}); });
    reject<InvalidAnswer>("t_max", [&] { plan.submit(1, {1,1,5,1}); });
    plan.submit(1, {1,2,4,1});
    reject<InvalidAnswer>("duplicate", [&] { plan.submit(2, {1,2,4,1}); });
    reject<InvalidAnswer>("missing", [&] { plan.evaluate(); });
    plan.submit(1, {1,1,2,1});
    check(plan.evaluate().cost() == 8, "future reservations in reverse order");
    Schedule overlap(p);
    overlap.submit(1, {1,1,2,1});
    overlap.submit(1, {1,2,3,1});
    reject<InvalidAnswer>("dependency", [&] { overlap.evaluate(); });

    for (const auto* bad : {"-1\n", "2\n", "0 debug\n", "1\n1 1 1\n",
                            "1\n1 1 1 1 5\n", "1\n", "0"}) {
        std::istringstream in(bad);
        reject<InvalidAnswer>("t=0", [&] { read_reply(in, 0, 1); });
    }
}

void resources() {
    const std::string requests = " 0 2 1 2 1 1 1 1 2 1 2 2 1 1 1 1 2 1";
    const auto p = parse("2 2 2 1 1" + requests);
    Schedule swap(p);
    swap.submit(0, {1,1,1,1});
    swap.submit(0, {2,1,1,2});
    swap.submit(0, {1,2,2,2});
    swap.submit(0, {2,2,2,1});
    // Net change is zero on both GPUs, but both copies coexist before release.
    reject<InvalidAnswer>("t=2: GPU 1 memory 2", [&] { swap.evaluate(); });

    Schedule migrate(p);
    migrate.submit(0, {1,1,1,1});
    migrate.submit(0, {1,2,2,2});
    migrate.submit(0, {2,1,3,1});
    migrate.submit(0, {2,2,4,1});
    const auto result = migrate.evaluate();
    check(result.peak_memory[1] == 1 && result.peak_memory[2] == 1, "copy then reuse");

    const auto crowded = parse("2 1 2 1" + requests);
    Schedule live(crowded);
    live.submit(0, {1,1,1,1});
    live.submit(0, {1,2,4,1});
    live.submit(0, {2,1,2,1});
    live.submit(0, {2,2,3,1});
    reject<InvalidAnswer>("memory", [&] { live.evaluate(); });

    const auto one = parse("2 1 1 2" + requests);
    Schedule concurrent(one);
    for (int id : {1, 2}) {
        concurrent.submit(0, {id,1,1,1});
        concurrent.submit(0, {id,2,2,1});
    }
    reject<InvalidAnswer>("concurrency", [&] { concurrent.evaluate(); });
}

void baseline() {
    // Request 2 is smaller. It reserves the highest-numbered GPU even though
    // request 1 occurs earlier in the input. Tied sizes keep request-ID order.
    const auto p = parse("3 2 1 6 2 0 3 1 2 1 1 1 1 2 3 2 2 1 1 1 1 2 2 "
                         "3 2 1 1 1 1 2 3");
    Baseline b(p, Mode::Literal);
    const auto first = b.step(0);
    check(first.size() == 2 && first[0].id == 1 && first[0].gpu == 1 &&
          first[1].id == 2 && first[1].gpu == 2, "reservation order");
    const auto next = b.step(1);
    check(next.size() == 2 && next[0].id == 3 && next[1].node == 2, "old FIFO first");

    // The smaller graph starts first even when both fit the same card.
    const auto q = parse("2 1 1 5 0 2 1 2 1 1 1 1 2 3 2 2 1 1 1 1 2 2");
    check(Baseline(q, Mode::Literal).step(0).at(0).id == 2, "small graph first");

    // Unsorted edges, concurrent fork, zero-size dependency and two-input join.
    const auto fork = parse("1 1 2 4 0 1 1 4 4 1 2 1 1 1 3 1 1 2 1 2 4 0 3 4 2");
    Baseline f(fork, Mode::Safe);
    check(f.step(0).size() == 1, "root");
    const auto ready = f.step(1);
    check(ready.size() == 2 && ready[0].node == 2 && ready[1].node == 3, "fork tie");
    check(f.step(2).empty() && f.step(3).at(0).node == 4 && f.done(), "join");
}

void scoring() {
    check(score(13, 13) == 1 && score(30, 13) == 0, "relative scoring");
    std::ostringstream text;
    text << "2000 1 1 1 0 2000 ";
    for (int i = 1; i <= 2000; ++i) text << i << " 2 1 1000 1000 1 2 1 ";
    const auto p = parse(text.str());
    Schedule plan(p);
    for (int id = 1; id <= 2000; ++id) {
        plan.submit(0, {id, 1, 2000 * id - 1999, 1});
        plan.submit(0, {id, 2, 2000 * id - 999, 1});
    }
    check(plan.evaluate().latency == 4002000000LL, "64-bit latency sum");
}

}  // namespace

int main() {
    try {
        input();
        protocol();
        resources();
        baseline();
        scoring();
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
    return 0;
}
