#pragma once

#include "autochart/cancellation.hpp"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <span>
#include <string>
#include <utility>
#include <vector>

namespace autochart {

struct HttpRequest {
    std::string url;
    std::vector<std::pair<std::string, std::string>> headers;
    // Sent with POST; empty for GET.
    std::string body;
    // Also receives the body of a 4xx answer, which says why the request was refused.
    bool keepsRefusalBody = false;
};

// Gets the answer's body piece by piece. totalBytes is 0 if the server does not tell.
using BodyReceiver = std::function<void(std::span<const std::byte> part, std::int64_t totalBytes)>;

class HttpClient {
public:
    virtual ~HttpClient() = default;

    // Returns the status code. The body is received for codes below 300, and for 4xx if the request
    // keeps it. Throws UserError without a
    // connection, and GenerationCancelled.
    virtual int send(const HttpRequest& request, const BodyReceiver& receive, const CancellationToken& cancellation) = 0;
};

}
