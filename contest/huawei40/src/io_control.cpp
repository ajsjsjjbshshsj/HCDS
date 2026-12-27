#include "baseline.hpp"
#include "live.hpp"

#include <iostream>

int main() {
    try {
        return hw40::play<hw40::Baseline>(hw40::Mode::Safe);
    } catch (const std::exception& e) {
        std::cerr << "hw40_io_control: " << e.what() << '\n';
        return 1;
    }
}
