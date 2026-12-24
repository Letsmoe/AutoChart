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
};

// Gets the answer's body piece by piece. totalBytes is 0 if the server does not tell.
using BodyReceiver = std::function<void(std::span<const std::byte> part, std::int64_t totalBytes)>;

class HttpClient {
public:
    virtual ~HttpClient() = default;

    // Returns the status code. The body is received for codes below 300 only. Throws UserError without a
    // connection, and GenerationCancelled.
    virtual int send(const HttpRequest& request, const BodyReceiver& receive, const CancellationToken& cancellation) = 0;
};

}
