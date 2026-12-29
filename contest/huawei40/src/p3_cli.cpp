#include "live.hpp"
#include "p3.hpp"

#include <iostream>
#include <string>

int main(int argc, char** argv) {
    using namespace hw40;
    try {
        const std::string option = argc == 1 ? "--online" : argv[1];
        P3Mode mode = P3Mode::Online;
        if (option == "--leaves") mode = P3Mode::Leaves;
        else if (option == "--split") mode = P3Mode::Split;
        else if (option == "--dynamic") mode = P3Mode::Dynamic;
        else if (option != "--online") throw std::invalid_argument("unknown P3 mode");
        if (argc > 2) throw std::invalid_argument("expected one P3 mode");
        return play<P3>(P3Options(mode), Ticks::Increasing);
    } catch (const std::exception& error) {
        std::cerr << "hw40_p3: " << error.what() << '\n';
        return 1;
    }
}
