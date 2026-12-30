#include "c_helpers.hpp"

#include "autochart/errors.hpp"

#include <cstdlib>
#include <cstring>

namespace autochart::pc {

char* givenText(const std::string& text) noexcept {
    auto* copy = static_cast<char*>(std::malloc(text.size() + 1));
    if (copy != nullptr) {
        std::memcpy(copy, text.c_str(), text.size() + 1);
    }
    return copy;
}

void giveError(char** error, const char* text) noexcept {
    if (error == nullptr) {
        return;
    }
    *error = static_cast<char*>(std::malloc(std::strlen(text) + 1));
    if (*error != nullptr) {
        std::strcpy(*error, text);
    }
}

std::string jsonText(const Json& content) {
    return content.dump(-1, ' ', false, Json::error_handler_t::replace);
}

std::string required(const char* text) {
    if (text == nullptr) {
        throw UserError("A text is missing.");
    }
    return text;
}

}
