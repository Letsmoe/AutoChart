#include "testing.hpp"

#include <iostream>

int main() {
    int failures = 0;
    for (const TestCase& testCase : testCases()) {
        try {
            testCase.body();
            std::cout << "ok   " << testCase.name << "\n";
        } catch (const std::exception& failure) {
            std::cout << "FAIL " << testCase.name << ": " << failure.what() << "\n";
            failures++;
        }
    }
    std::cout << testCases().size() - failures << "/" << testCases().size() << " tests passed\n";
    return failures != 0;
}
