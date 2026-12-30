#pragma once

#include <nlohmann/json.hpp>

#include <exception>
#include <string>

// What every function of the C interface needs.
namespace autochart::pc {

using Json = nlohmann::json;

// A copy for the caller. Null if there is no memory for it.
char* givenText(const std::string& text) noexcept;
void giveError(char** error, const char* text) noexcept;
std::string jsonText(const Json& content);
// Throws UserError for null.
std::string required(const char* text);

// Runs what may throw and turns every exception into the fallback and an error text.
template <typename Result, typename Action>
Result guarded(char** error, Result fallback, const Action& action) noexcept {
    try {
        return action();
    } catch (const std::exception& failure) {
        giveError(error, failure.what());
    } catch (...) {
        giveError(error, "Something went wrong.");
    }
    return fallback;
}

}
