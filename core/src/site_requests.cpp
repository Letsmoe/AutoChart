#include "site_requests.hpp"

#include "autochart/errors.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <cstdio>

namespace autochart {
namespace {

constexpr int tooManyRequests = 429;

}

SiteAnswer askSite(HttpClient& client, HttpRequest request, std::size_t maxBytes, const CancellationToken& cancellation,
                   const std::function<void(double fraction)>& reportProgress) {
    SiteAnswer answer;
    std::int64_t expected = 0;
    const auto receive = [&](std::span<const std::byte> part, std::int64_t totalBytes) {
        if (part.size() > maxBytes - answer.content.size()) {
            throw UserError("The site sent more than expected");
        }
        answer.content.insert(answer.content.end(), part.begin(), part.end());
        expected = totalBytes;
        if (totalBytes > 0) {
            reportProgress(std::min(1.0, static_cast<double>(answer.content.size()) / static_cast<double>(totalBytes)));
        }
    };
    // Android's own name for itself would tell the headset's model and system version.
    request.headers.emplace_back("User-Agent", "AutoChart");
    answer.status = client.send(request, receive, cancellation);
    if (expected > 0 && answer.content.size() != static_cast<std::size_t>(expected)) {
        throw UserError("The download is incomplete. Try again");
    }
    return answer;
}

void throwRefused(int status) {
    if (status == tooManyRequests) {
        throw UserError("Too many requests. Try again in a minute");
    }
    throw UserError("The site does not answer (error " + std::to_string(status) + ")");
}

std::string urlEncoded(const std::string& text) {
    std::string encoded;
    for (unsigned char character : text) {
        if (std::isalnum(character)) {
            encoded.push_back(static_cast<char>(character));
            continue;
        }
        std::array<char, 4> code{};
        std::snprintf(code.data(), code.size(), "%%%02X", character);
        encoded += code.data();
    }
    return encoded;
}

}
