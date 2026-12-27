#pragma once

#include "decoration/light_elements.hpp"

namespace autochart {

// In which order a delay goes through the members of a group. Members with the same rank go together.
struct MemberRanks {
    struct Member {
        std::size_t thing = 0;
        std::size_t rank = 0;
    };

    // Each of them once.
    std::vector<Member> members;
    // Of different ranks.
    std::size_t count = 0;
};

MemberRanks memberRanks(const ElementShow& show, const ElementGroup& group);

}
