#include "balanced.hpp"
#include "live.hpp"

#include <iostream>

// The judge owns argv. Local comparisons use the separate hw40_p1 command.
int main() {
    try {
        return hw40::play<hw40::Balanced>(true, hw40::Ticks::Increasing);
    } catch (const std::exception& e) {
        std::cerr << "hw40: " << e.what() << '\n';
        return 1;
    }
}
