#pragma once

#include "decoration/light_elements.hpp"

#include <unordered_map>

namespace autochart {

// Whether an object of the stage is one that a show looks for. Its path has the name of the scene, then for every
// object from the root down its number among its siblings and its name, such as
// "BigMirrorEnvironment.[0]Environment.[7]Construction". A * in the search stands for any number.
bool isFoundBy(const StageSearch& search, std::string_view path);

// The paths of all objects of a stage, for shows that look for thousands of them.
class StagePaths {
public:
    void add(std::string path);

    // By the order in which they were added, the first one first.
    std::vector<std::size_t> find(const StageSearch& search) const;

private:
    // Those for which it is worth a closer look.
    std::vector<std::size_t> candidates(const StageSearch& search) const;

    std::vector<std::string> paths;
    // By what is left of a path if every number in it counts as the same.
    std::unordered_map<std::string, std::vector<std::size_t>> byShape;
};

}
