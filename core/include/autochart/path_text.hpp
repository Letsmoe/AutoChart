#pragma once

#include <filesystem>
#include <string>

namespace autochart {

// Text is UTF-8 everywhere in the mod. The conversions that std::filesystem::path has itself use the system's
// code page on Windows, which cannot hold every name.
inline std::string utf8Text(const std::filesystem::path& path) {
    const std::u8string text = path.u8string();
    return {text.begin(), text.end()};
}

inline std::filesystem::path utf8Path(const std::string& text) {
    return {std::u8string(text.begin(), text.end())};
}

}
