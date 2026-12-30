#pragma once

#include "autochart/http_client.hpp"

namespace autochart::pc {

// Uses the player's Windows settings for proxies and certificates. Follows no redirects, since a request may carry the
// key to the account. WinINet and not WinHTTP, whose name BSIPA's loader takes in the game's folder.
class WindowsHttpClient : public HttpClient {
public:
    int send(const HttpRequest& request, const BodyReceiver& receive, const CancellationToken& cancellation) override;
};

}
