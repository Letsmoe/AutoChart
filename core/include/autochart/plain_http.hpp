#pragma once

#include "autochart/http_client.hpp"

#include <chrono>

namespace autochart {

// HTTP without encryption over plain sockets, for a build against a site on the player's own computer, which
// Android's client refuses for the game. Only talks to localhost.
class PlainHttpClient : public HttpClient {
public:
    explicit PlainHttpClient(std::chrono::milliseconds timeout = std::chrono::seconds(15)) : timeout(timeout) {}

    int send(const HttpRequest& request, const BodyReceiver& receive, const CancellationToken& cancellation) override;

private:
    const std::chrono::milliseconds timeout;
};

}
