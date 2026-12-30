#pragma once

#include <cstddef>
#include <string_view>

// The file of a play, which the mod writes and reads.
namespace autochart::playFormat {

inline constexpr std::string_view fileStart{"ACRP\x01\x00\x00\x00", 8};
inline constexpr std::size_t poseColumns = 7;
inline constexpr std::size_t frameColumns = 1 + 3 * poseColumns;
inline constexpr std::size_t eventBytes = 28;
inline constexpr double ticksPerSecond = 10'000;
inline constexpr int rotationSteps = 2047;
inline constexpr int linkMark = 2;

}
