#include "baseline.hpp"

#include <iostream>
#include <stdexcept>
#include <string>

int main(int argc, char** argv) {
    using namespace hw40;
    std::ios::sync_with_stdio(false);
    std::cin.tie(nullptr);
    try {
        const std::string option = argc == 1 ? "--safe" : argv[1];
        if (argc > 2 || (option != "--safe" && option != "--literal")) {
            throw std::runtime_error("usage: hw40_solver [--safe|--literal]");
        }
        Problem p = read_header(std::cin);
        const bool safe = option == "--safe";
        Baseline solver(p, safe ? Mode::Safe : Mode::Literal);
        for (int t = 0; !solver.done(); ++t) {
            if (p.all_arrived() && t >= p.deadline()) {
                throw std::runtime_error("no legal start left before t_max; try --safe");
            }
            read_round(std::cin, p, t);
            auto launches = solver.step(t);
            // After the last arrival no unseen request can change a decision.
            // Bundle the remaining future starts in this very reply (PDF example).
            if (safe && p.all_arrived()) {
                int now = t;
                launches.reserve(p.kernel_count);
                while (!solver.done()) {
                    now = solver.next_change(now);
                    if (now >= p.deadline()) throw std::logic_error("safe plan stalled");
                    const auto batch = solver.step(now);
                    launches.insert(launches.end(), batch.begin(), batch.end());
                }
            }
            write_decisions(std::cout, launches);
            if (!std::cout) throw std::runtime_error("cannot write reply");
        }
    } catch (const std::exception& e) {
        std::cerr << "hw40_solver: " << e.what() << '\n';
        return 1;
    }
    return 0;
}
