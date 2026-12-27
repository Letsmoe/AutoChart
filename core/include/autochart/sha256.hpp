#pragma once

#include <cstddef>
#include <span>
#include <string>

namespace autochart {

// In lower-case hexadecimal digits.
std::string sha256(std::span<const std::byte> content);

}
