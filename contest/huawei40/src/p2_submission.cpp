#include "live.hpp"
#include "p2.hpp"

#include <iostream>

int main() {
    try {
        return hw40::play<hw40::P2>(hw40::P2Options(), hw40::Ticks::Increasing);
    } catch (const std::exception& error) {
        std::cerr << "hw40: " << error.what() << '\n';
        return 1;
    }
}
