#include "balanced.hpp"
#include "live.hpp"

#include <iostream>
#include <string_view>

int main(int argc, char** argv) {
    try {
        const bool work_only = argc == 2 && std::string_view(argv[1]) == "--work-only";
        if (argc != 1 && !work_only) {
            throw std::invalid_argument("usage: hw40_p1 [--work-only]");
        }
        return hw40::play<hw40::Balanced>(!work_only, hw40::Ticks::Increasing);
    } catch (const std::exception& e) {
        std::cerr << "hw40_p1: " << e.what() << '\n';
        return 1;
    }
}
