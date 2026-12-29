#include "baseline.hpp"
#include "judge.hpp"

#include <fstream>
#include <iomanip>
#include <iostream>
#include <optional>
#include <stdexcept>
#include <string>

namespace {
using namespace hw40;

std::optional<Metrics> reference(const Problem& p, Mode mode) {
    Schedule plan(p);
    Baseline solver(p, mode);
    for (int t = 0; !solver.done(); t = solver.next_change(t)) {
        if (t >= p.deadline()) {
            if (mode == Mode::Literal) return std::nullopt;
            throw std::logic_error("safe reference failed to finish");
        }
        for (const Launch& l : solver.step(t)) plan.submit(t, l);
    }
    return plan.evaluate();
}

Metrics run(const Problem& p, std::istream& replies, bool live, std::ostream* save) {
    Schedule plan(p);
    if (live) write_header(std::cout, p);
    int next_id = 1;
    int remaining = p.kernel_count;
    for (int t = 0; !plan.done(); ++t) {
        if (t >= p.deadline()) throw InvalidAnswer("incomplete schedule at t_max");
        if (live) write_round(std::cout, p, t, next_id);
        const auto launches = read_reply(replies, t, remaining);
        if (save) write_decisions(*save, launches);
        for (const auto& launch : launches) plan.submit(t, launch);
        remaining -= int(launches.size());
    }
    check_end(replies);
    return plan.evaluate();
}

void report(std::ostream& out, const Metrics& result,
            const std::optional<Metrics>& literal, const Metrics& safe) {
    out << "VALID sum_D=" << result.latency << " max_C=" << result.last
        << " max_F=" << result.first_wait << " V=" << result.cost() << '\n';
    out << std::fixed << std::setprecision(9);
    if (literal) {
        out << "V_literal=" << literal->cost()
            << " score_vs_literal=" << score(result.cost(), literal->cost()) << '\n';
    } else {
        out << "V_literal=NA score_vs_literal=NA (start past t_max)\n";
    }
    out << "V_safe=" << safe.cost() << " score_vs_safe=" << score(result.cost(), safe.cost())
        << '\n';
    for (int g = 1; g < int(result.peak_memory.size()); ++g) {
        out << "GPU " << g << " peak_memory=" << result.peak_memory[g]
            << " peak_concurrency=" << result.peak_concurrency[g] << '\n';
    }
}

}  // namespace

int main(int argc, char** argv) {
    using namespace hw40;
    std::ios::sync_with_stdio(false);
    std::cin.tie(nullptr);
    const bool live = argc >= 3 && std::string(argv[2]) == "--interact";
    std::ostream& log = live ? std::cerr : std::cout;
    try {
        if (argc < 3 || argc > 4 || (!live && argc != 3)) {
            throw std::runtime_error(
                "usage: hw40_judge CASE ANSWERS | hw40_judge CASE --interact [SAVE]");
        }
        std::ifstream input(argv[1]);
        if (!input) throw std::runtime_error("cannot open case");
        const Problem p = read_case(input);
        std::ifstream answers;
        std::ofstream save;
        if (!live) {
            answers.open(argv[2]);
            if (!answers) throw std::runtime_error("cannot open answers");
        } else if (argc == 4) {
            if (std::ifstream(argv[3])) throw std::runtime_error("SAVE already exists");
            save.exceptions(std::ios::failbit | std::ios::badbit);
            save.open(argv[3]);
        }
        const Metrics result = run(p, live ? std::cin : answers, live,
                                   save.is_open() ? &save : nullptr);
        try {
            const auto literal = reference(p, Mode::Literal);
            const auto safe = reference(p, Mode::Safe);
            report(log, result, literal, safe.value());
        } catch (const InvalidAnswer& e) {
            throw std::logic_error(std::string("internal reference error: ") + e.what());
        }
        return 0;
    } catch (const InvalidAnswer& e) {
        log << "INVALID score=0 " << e.what() << '\n';
        return 1;
    } catch (const std::exception& e) {
        std::cerr << "hw40_judge: " << e.what() << '\n';
        return 2;
    }
}
