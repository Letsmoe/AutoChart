#include "windows_http_client.hpp"

#include "autochart/errors.hpp"
#include "autochart/path_text.hpp"

#include <windows.h>
#include <wininet.h>

#include <algorithm>
#include <array>
#include <charconv>
#include <memory>
#include <type_traits>
#include <vector>

namespace autochart::pc {
namespace {

constexpr DWORD timeoutMilliseconds = 15'000;
constexpr std::size_t partBytes = std::size_t{64} * 1024;
constexpr DWORD requestFlags = INTERNET_FLAG_RELOAD | INTERNET_FLAG_NO_CACHE_WRITE | INTERNET_FLAG_NO_COOKIES | INTERNET_FLAG_NO_UI |
                               INTERNET_FLAG_NO_AUTH | INTERNET_FLAG_NO_AUTO_REDIRECT;

struct HandleCloser {
    void operator()(HINTERNET handle) const {
        InternetCloseHandle(handle);
    }
};

using Handle = std::unique_ptr<std::remove_pointer_t<HINTERNET>, HandleCloser>;

[[noreturn]] void throwNoConnection() {
    throw UserError("No connection. Check your internet");
}

void check(bool hasWorked) {
    if (!hasWorked) {
        throwNoConnection();
    }
}

Handle checked(HINTERNET handle) {
    check(handle != nullptr);
    return Handle(handle);
}

std::wstring wideText(const std::string& text) {
    return utf8Path(text).wstring();
}

struct Address {
    std::wstring host;
    std::wstring path;
    INTERNET_PORT port = 0;
    bool isSecure = false;
};

Address addressOf(const std::string& url) {
    const std::wstring text = wideText(url);
    URL_COMPONENTSW parts{};
    parts.dwStructSize = sizeof(parts);
    parts.dwHostNameLength = 1;
    parts.dwUrlPathLength = 1;
    parts.dwExtraInfoLength = 1;
    if (InternetCrackUrlW(text.c_str(), 0, 0, &parts) == FALSE) {
        throw UserError("The site's address is wrong");
    }
    return {.host = std::wstring(parts.lpszHostName, parts.dwHostNameLength),
            .path = std::wstring(parts.lpszUrlPath, parts.dwUrlPathLength) + std::wstring(parts.lpszExtraInfo, parts.dwExtraInfoLength),
            .port = parts.nPort,
            .isSecure = parts.nScheme == INTERNET_SCHEME_HTTPS};
}

// Only a build for a site on the player's own computer talks to it without encryption.
#ifdef AUTOCHART_LOCAL_SITE
bool isOnThisComputer(const Address& address) {
    return address.host == L"localhost" || address.host == L"127.0.0.1";
}
#else
bool isOnThisComputer(const Address&) {
    return false;
}
#endif

Handle openSession() {
    Handle session = checked(InternetOpenW(nullptr, INTERNET_OPEN_TYPE_PRECONFIG, nullptr, nullptr, 0));
    for (DWORD option : {INTERNET_OPTION_CONNECT_TIMEOUT, INTERNET_OPTION_SEND_TIMEOUT, INTERNET_OPTION_RECEIVE_TIMEOUT}) {
        DWORD timeout = timeoutMilliseconds;
        InternetSetOptionW(session.get(), option, &timeout, sizeof(timeout));
    }
    return session;
}

Handle openRequest(HINTERNET connection, const Address& address, bool hasBody) {
    const wchar_t* method = L"GET";
    if (hasBody) {
        method = L"POST";
    }
    DWORD flags = requestFlags;
    if (address.isSecure) {
        flags |= INTERNET_FLAG_SECURE;
    }
    return checked(HttpOpenRequestW(connection, method, address.path.c_str(), nullptr, nullptr, nullptr, flags, 0));
}

void addHeaders(HINTERNET request, const HttpRequest& content) {
    for (const auto& [name, value] : content.headers) {
        const std::wstring line = wideText(name + ": " + value + "\r\n");
        check(HttpAddRequestHeadersW(request, line.c_str(), static_cast<DWORD>(line.size()),
                                     HTTP_ADDREQ_FLAG_ADD | HTTP_ADDREQ_FLAG_REPLACE) != FALSE);
    }
}

// In parts, so that a large upload can be cancelled.
void sendBody(HINTERNET request, const std::string& body, const CancellationToken& cancellation) {
    INTERNET_BUFFERSW size{};
    size.dwStructSize = sizeof(size);
    size.dwBufferTotal = static_cast<DWORD>(body.size());
    check(HttpSendRequestExW(request, &size, nullptr, 0, 0) != FALSE);
    std::size_t sent = 0;
    while (sent < body.size()) {
        cancellation.throwIfCancelled();
        DWORD written = 0;
        const auto count = static_cast<DWORD>(std::min(partBytes, body.size() - sent));
        check(InternetWriteFile(request, body.data() + sent, count, &written) != FALSE && written > 0);
        sent += written;
    }
    check(HttpEndRequestW(request, nullptr, 0, 0) != FALSE);
}

int statusOf(HINTERNET request) {
    DWORD status = 0;
    DWORD size = sizeof(status);
    check(HttpQueryInfoW(request, HTTP_QUERY_STATUS_CODE | HTTP_QUERY_FLAG_NUMBER, &status, &size, nullptr) != FALSE);
    return static_cast<int>(status);
}

// 0 if the server does not tell.
std::int64_t lengthOf(HINTERNET request) {
    std::array<char, 32> text{};
    auto size = static_cast<DWORD>(text.size());
    if (HttpQueryInfoA(request, HTTP_QUERY_CONTENT_LENGTH, text.data(), &size, nullptr) == FALSE) {
        return 0;
    }
    std::int64_t length = 0;
    std::from_chars(text.data(), text.data() + size, length);
    return std::max<std::int64_t>(length, 0);
}

void receiveBody(HINTERNET request, const BodyReceiver& receive, const CancellationToken& cancellation) {
    const std::int64_t totalBytes = lengthOf(request);
    std::vector<std::byte> part(partBytes);
    while (true) {
        cancellation.throwIfCancelled();
        DWORD size = 0;
        check(InternetReadFile(request, part.data(), static_cast<DWORD>(part.size()), &size) != FALSE);
        if (size == 0) {
            return;
        }
        receive(std::span(part).first(size), totalBytes);
    }
}

}

int WindowsHttpClient::send(const HttpRequest& request, const BodyReceiver& receive, const CancellationToken& cancellation) {
    cancellation.throwIfCancelled();
    const Address address = addressOf(request.url);
    if (!address.isSecure && !isOnThisComputer(address)) {
        throw UserError("The site's address is not encrypted");
    }
    const Handle session = openSession();
    const Handle connection =
        checked(InternetConnectW(session.get(), address.host.c_str(), address.port, nullptr, nullptr, INTERNET_SERVICE_HTTP, 0, 0));
    const Handle exchange = openRequest(connection.get(), address, !request.body.empty());
    addHeaders(exchange.get(), request);
    if (request.body.empty()) {
        check(HttpSendRequestW(exchange.get(), nullptr, 0, nullptr, 0) != FALSE);
    } else {
        sendBody(exchange.get(), request.body, cancellation);
    }
    cancellation.throwIfCancelled();
    const int status = statusOf(exchange.get());
    const bool isRefused = status >= 400 && status < 500;
    if (status < 300 || (isRefused && request.keepsRefusalBody)) {
        receiveBody(exchange.get(), receive, cancellation);
    }
    return status;
}

}
