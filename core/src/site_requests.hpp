#pragma once

#include "autochart/http_client.hpp"

#include <cstddef>
#include <functional>
#include <string>
#include <vector>

// What all requests to the site have in common.
namespace autochart {

struct SiteAnswer {
    int status = 0;
    std::vector<std::byte> content;
};

inline void ignoreProgress(double) {}

// Throws UserError when the answer is larger than allowed or breaks off. Every status code is an answer.
SiteAnswer askSite(HttpClient& client, HttpRequest request, std::size_t maxBytes, const CancellationToken& cancellation,
                   const std::function<void(double fraction)>& reportProgress = ignoreProgress);

// For status codes that mean the same everywhere.
[[noreturn]] void throwRefused(int status);

std::string urlEncoded(const std::string& text);

}
