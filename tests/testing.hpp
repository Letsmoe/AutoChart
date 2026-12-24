#pragma once

#include <functional>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

struct TestCase {
    std::string name;
    std::function<void()> body;
};

inline std::vector<TestCase>& testCases() {
    static std::vector<TestCase> cases;
    return cases;
}

struct TestRegistration {
    TestRegistration(const std::string& name, std::function<void()> body) {
        testCases().push_back({name, std::move(body)});
    }
};

#define TEST(name)                                                  \
    static void name();                                             \
    static const TestRegistration registration_##name(#name, name); \
    static void name()

#define CHECK(condition)                                               \
    do {                                                               \
        if (!(condition)) {                                            \
            std::ostringstream message;                                \
            message << __FILE__ << ":" << __LINE__ << ": " #condition; \
            throw std::runtime_error(message.str());                   \
        }                                                              \
    } while (false)

#define CHECK_THROWS(expression, exceptionType) \
    do {                                        \
        bool threw = false;                     \
        try {                                   \
            (void)(expression);                 \
        } catch (const exceptionType&) {        \
            threw = true;                       \
        }                                       \
        CHECK(threw);                           \
    } while (false)
