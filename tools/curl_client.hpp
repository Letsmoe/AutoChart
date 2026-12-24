#pragma once

#include "autochart/errors.hpp"
#include "autochart/http_client.hpp"

#include <curl/curl.h>

#include <memory>

namespace autochart {

// PC stand-in for the headset's HTTP client.
class CurlClient : public HttpClient {
public:
    int send(const HttpRequest& request, const BodyReceiver& receive, const CancellationToken& cancellation) override {
        const std::unique_ptr<CURL, void (*)(CURL*)> handle(curl_easy_init(), curl_easy_cleanup);
        const std::unique_ptr<curl_slist, void (*)(curl_slist*)> headers(headerList(request), curl_slist_free_all);
        Transfer transfer{handle.get(), receive, cancellation};
        curl_easy_setopt(handle.get(), CURLOPT_URL, request.url.c_str());
        curl_easy_setopt(handle.get(), CURLOPT_HTTPHEADER, headers.get());
        curl_easy_setopt(handle.get(), CURLOPT_FOLLOWLOCATION, 1L);
        curl_easy_setopt(handle.get(), CURLOPT_CONNECTTIMEOUT, 15L);
        curl_easy_setopt(handle.get(), CURLOPT_WRITEFUNCTION, receivePart);
        curl_easy_setopt(handle.get(), CURLOPT_WRITEDATA, &transfer);
        if (!request.body.empty()) {
            curl_easy_setopt(handle.get(), CURLOPT_POSTFIELDSIZE, static_cast<long>(request.body.size()));
            curl_easy_setopt(handle.get(), CURLOPT_POSTFIELDS, request.body.c_str());
        }
        const CURLcode result = curl_easy_perform(handle.get());
        cancellation.throwIfCancelled();
        if (result != CURLE_OK) {
            throw UserError(std::string("No connection: ") + curl_easy_strerror(result));
        }
        return statusOf(handle.get());
    }

private:
    struct Transfer {
        CURL* handle;
        const BodyReceiver& receive;
        const CancellationToken& cancellation;
    };

    static curl_slist* headerList(const HttpRequest& request) {
        curl_slist* list = nullptr;
        for (const auto& [name, value] : request.headers) {
            list = curl_slist_append(list, (name + ": " + value).c_str());
        }
        return list;
    }

    static int statusOf(CURL* handle) {
        long status = 0;
        curl_easy_getinfo(handle, CURLINFO_RESPONSE_CODE, &status);
        return static_cast<int>(status);
    }

    // Returning another size than was given stops the transfer.
    static std::size_t receivePart(char* data, std::size_t, std::size_t size, void* userData) {
        const Transfer& transfer = *static_cast<Transfer*>(userData);
        if (transfer.cancellation.isCancelled()) {
            return size + 1;
        }
        if (statusOf(transfer.handle) >= 300) {
            return size;
        }
        curl_off_t totalBytes = 0;
        curl_easy_getinfo(transfer.handle, CURLINFO_CONTENT_LENGTH_DOWNLOAD_T, &totalBytes);
        transfer.receive(std::as_bytes(std::span(data, size)), std::max<curl_off_t>(totalBytes, 0));
        return size;
    }
};

}
