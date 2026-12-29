#include "live.hpp"
#include "p2.hpp"

#include <iostream>
#include <string>

int main(int argc, char** argv) {
    using namespace hw40;
    try {
        const std::string option = argc == 1 ? "--search" : argv[1];
        P2Mode mode = P2Mode::Search;
        if (option == "--rebuild") mode = P2Mode::Rebuild;
        else if (option == "--priority") mode = P2Mode::Priority;
        else if (option == "--paths") mode = P2Mode::Paths;
        else if (option == "--single") mode = P2Mode::Single;
        else if (option == "--baseline") mode = P2Mode::Baseline;
        else if (option != "--search") throw std::invalid_argument("unknown P2 mode");
        if (argc > 2) throw std::invalid_argument("expected one P2 mode");
        return play<P2>(P2Options(mode), Ticks::Increasing);
    } catch (const std::exception& error) {
        std::cerr << "hw40_p2: " << error.what() << '\n';
        return 1;
    }
}
