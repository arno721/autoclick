#include "test_api.h"

#include <exception>
#include <iostream>

int main() {
    try {
        run_core_tests();
        run_persistence_tests();
        run_v2_tests();
        std::cout << "All tests passed\n";
        return 0;
    } catch (const std::exception& exception) {
        std::cerr << "Test failure: " << exception.what() << '\n';
        return 1;
    }
}
