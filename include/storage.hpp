#pragma once

#include <cstdint>
#include <filesystem>

namespace autochart {

inline constexpr std::uintmax_t minFreeBytes = 1'000'000'000;

// Also true if it cannot be told.
inline bool hasFreeStorage(const std::filesystem::path& folder) {
    std::error_code failure;
    const std::filesystem::space_info space = std::filesystem::space(folder, failure);
    return failure || space.available >= minFreeBytes;
}

}
