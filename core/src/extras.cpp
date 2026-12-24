#include "autochart/extras.hpp"

#include <array>
#include <sstream>
#include <utility>

namespace autochart {
namespace {

using Switch = std::pair<const char*, bool ExtraSwitches::*>;

constexpr std::array<Switch, 5> namedSwitches{{
    {"arcs", &ExtraSwitches::arcs},
    {"chains", &ExtraSwitches::chains},
    {"bombs", &ExtraSwitches::bombs},
    {"walls", &ExtraSwitches::walls},
    {"lights", &ExtraSwitches::lights},
}};

}

ExtraSwitches bothOn(const ExtraSwitches& first, const ExtraSwitches& second) {
    ExtraSwitches both;
    for (const auto& [name, isOn] : namedSwitches) {
        both.*isOn = first.*isOn && second.*isOn;
    }
    return both;
}

std::string switchedOff(const ExtraSwitches& switches) {
    std::string names;
    for (const auto& [name, isOn] : namedSwitches) {
        if (switches.*isOn) {
            continue;
        }
        if (!names.empty()) {
            names += " ";
        }
        names += name;
    }
    return names;
}

ExtraSwitches switchesWithout(const std::string& names) {
    ExtraSwitches switches;
    std::istringstream words(names);
    for (std::string word; words >> word;) {
        for (const auto& [name, isOn] : namedSwitches) {
            switches.*isOn = switches.*isOn && word != name;
        }
    }
    return switches;
}

}
