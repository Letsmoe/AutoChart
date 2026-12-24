#pragma once

#include <chrono>

namespace autochart {

// Adds the seconds until it goes out of scope to a total.
class Stopwatch {
public:
    explicit Stopwatch(double& total) : total(total), started(std::chrono::steady_clock::now()) {}

    Stopwatch(const Stopwatch&) = delete;
    Stopwatch& operator=(const Stopwatch&) = delete;

    ~Stopwatch() {
        total += std::chrono::duration<double>(std::chrono::steady_clock::now() - started).count();
    }

private:
    double& total;
    std::chrono::steady_clock::time_point started;
};

}
