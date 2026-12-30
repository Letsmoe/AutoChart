#pragma once

#include <algorithm>
#include <numeric>
#include <random>
#include <vector>

namespace autochart {

// Draws a place, each as likely as its weight. std::discrete_distribution gives other places for the same seed from
// one standard library to the next; this is what libc++ makes of it, which the headset uses.
inline std::size_t weightedDraw(std::vector<double> weights, std::mt19937& random) {
    const double drawn = std::generate_canonical<double, 53>(random);
    const double sum = std::accumulate(weights.begin(), weights.end(), 0.0);
    std::ranges::transform(weights, weights.begin(), [sum](double weight) { return weight / sum; });
    std::partial_sum(weights.begin(), weights.end(), weights.begin());
    const auto place = std::upper_bound(weights.begin(), weights.end() - 1, drawn);
    return static_cast<std::size_t>(place - weights.begin());
}

}
