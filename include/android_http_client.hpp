#pragma once

#include "autochart/http_client.hpp"

namespace autochart {

// Sends requests with Android's own HTTPS. Can be used from several threads at once.
class AndroidHttpClient : public HttpClient {
public:
    int send(const HttpRequest& request, const BodyReceiver& receive, const CancellationToken& cancellation) override;
};

}
