#include "member_order.hpp"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <numeric>
#include <unordered_set>

namespace autochart {
namespace {

// Metres within which members are equally far away.
constexpr double sameDistance = 0.001;

using Ranks = std::vector<std::size_t>;

std::vector<std::size_t> withoutRepeats(const std::vector<Membership>& members) {
    std::unordered_set<std::size_t> known;
    std::vector<std::size_t> things;
    for (const Membership& member : members) {
        if (known.insert(member.thing).second) {
            things.push_back(member.thing);
        }
    }
    return things;
}

Triple restPlace(const ElementShow& show, std::size_t thing) {
    if (thing < show.elements.size()) {
        return show.elements[thing].position.value_or(Triple{});
    }
    const ElementGroup& group = show.groups[thing - show.elements.size()];
    return {group.position[0] + group.pivot[0], group.position[1] + group.pivot[1], group.position[2] + group.pivot[2]};
}

double distance(const Triple& first, const Triple& second) {
    return std::hypot(double{first[0]} - second[0], double{first[1]} - second[1], double{first[2]} - second[2]);
}

Ranks listedRanks(std::size_t count) {
    Ranks ranks(count);
    std::iota(ranks.begin(), ranks.end(), 0);
    return ranks;
}

Ranks middleRanks(std::size_t count) {
    Ranks ranks(count);
    const double middle = (static_cast<double>(count) - 1) / 2;
    for (std::size_t index = 0; index < count; index++) {
        ranks[index] = static_cast<std::size_t>(std::abs(static_cast<double>(index) - middle));
    }
    return ranks;
}

Ranks distanceRanks(const std::vector<double>& distances) {
    Ranks nearestFirst = listedRanks(distances.size());
    std::ranges::stable_sort(nearestFirst, {}, [&](std::size_t index) { return distances[index]; });
    Ranks ranks(distances.size(), 0);
    std::size_t rank = 0;
    double begin = distances[nearestFirst.front()];
    for (const std::size_t index : nearestFirst) {
        if (distances[index] - begin > sameDistance) {
            rank++;
            begin = distances[index];
        }
        ranks[index] = rank;
    }
    return ranks;
}

// Fisher and Yates' shuffle with a simple generator, so that it comes out as on the site.
Ranks shuffledRanks(std::size_t count, std::uint32_t seed) {
    Ranks order = listedRanks(count);
    std::uint64_t state = seed;
    for (std::size_t last = count - 1; last > 0; last--) {
        state = (state * 1664525 + 1013904223) & 0xFFFFFFFF;
        std::swap(order[last], order[state * (last + 1) >> 32]);
    }
    Ranks ranks(count);
    for (std::size_t rank = 0; rank < count; rank++) {
        ranks[order[rank]] = rank;
    }
    return ranks;
}

Ranks ranksOf(const ElementShow& show, const ElementGroup& group, const std::vector<std::size_t>& things) {
    switch (group.order) {
        case MemberOrder::Listed:
            return listedRanks(things.size());
        case MemberOrder::Middle:
            return middleRanks(things.size());
        case MemberOrder::Random:
            return shuffledRanks(things.size(), group.seed);
        case MemberOrder::Distance:
            break;
    }
    std::vector<double> distances;
    std::ranges::transform(things, std::back_inserter(distances),
                           [&](std::size_t thing) { return distance(restPlace(show, thing), group.pivot); });
    return distanceRanks(distances);
}

}

MemberRanks memberRanks(const ElementShow& show, const ElementGroup& group) {
    const std::vector<std::size_t> things = withoutRepeats(group.members);
    if (things.empty()) {
        return {};
    }
    const Ranks ranks = ranksOf(show, group, things);
    MemberRanks result{.members = {}, .count = std::ranges::max(ranks) + 1};
    for (std::size_t index = 0; index < things.size(); index++) {
        result.members.push_back({.thing = things[index], .rank = ranks[index]});
    }
    return result;
}

}
