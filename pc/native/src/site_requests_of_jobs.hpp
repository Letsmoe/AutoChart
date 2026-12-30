#pragma once

#include "autochart/account_site.hpp"
#include "autochart/community_levels.hpp"
#include "autochart/path_text.hpp"
#include "job.hpp"

#include <nlohmann/json.hpp>

#include <filesystem>
#include <string>

// What the requests of all jobs that ask the site have in common.
namespace autochart::pc {

inline std::string siteAddress(const nlohmann::json& request) {
    return request.value("site", std::string(communityAddress));
}

inline std::filesystem::path pathIn(const nlohmann::json& request, const char* name) {
    return utf8Path(request.at(name).get<std::string>());
}

inline std::string tokenIn(const nlohmann::json& request) {
    return request.at("token").get<std::string>();
}

// The answer to a question about the account, or that the site no longer knows the token.
template <typename Question>
JobAnswer answerOfAccount(const Question& question) {
    try {
        nlohmann::json content = question();
        content["isUnlinked"] = false;
        return {.content = std::move(content)};
    } catch (const AccountUnlinked&) {
        return {.content = {{"isUnlinked", true}}};
    }
}

}
