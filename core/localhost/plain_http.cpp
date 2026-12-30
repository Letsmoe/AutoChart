#include "autochart/plain_http.hpp"

#include "autochart/errors.hpp"

#include <netdb.h>
#include <sys/socket.h>
#include <unistd.h>

#include <algorithm>
#include <cctype>
#include <charconv>
#include <memory>
#include <optional>
#include <string_view>

namespace autochart {
namespace {

constexpr std::string_view scheme = "http://";
constexpr std::string_view onlyHost = "localhost";
constexpr std::size_t partBytes = 64 * 1024;
constexpr std::size_t mostHeaderBytes = 64 * 1024;
constexpr int mostRedirects = 5;

UserError noConnection() {
    return UserError("No connection to the test site");
}

struct PlainAddress {
    std::string host;
    std::string port = "80";
    std::string path = "/";
};

PlainAddress parsedAddress(const std::string& url) {
    if (!url.starts_with(scheme)) {
        throw noConnection();
    }
    const std::size_t slash = url.find('/', scheme.size());
    PlainAddress address{.host = url.substr(scheme.size(), slash - scheme.size())};
    if (slash != std::string::npos) {
        address.path = url.substr(slash);
    }
    const std::size_t colon = address.host.rfind(':');
    if (colon != std::string::npos) {
        address.port = address.host.substr(colon + 1);
        address.host.resize(colon);
    }
    if (address.host != onlyHost) {
        throw noConnection();
    }
    return address;
}

std::string origin(const PlainAddress& address) {
    return std::string(scheme) + address.host + ":" + address.port;
}

timeval timeValue(std::chrono::milliseconds duration) {
    const auto seconds = std::chrono::duration_cast<std::chrono::seconds>(duration);
    const auto rest = std::chrono::duration_cast<std::chrono::microseconds>(duration - seconds);
    return {.tv_sec = static_cast<time_t>(seconds.count()), .tv_usec = static_cast<suseconds_t>(rest.count())};
}

// Negative if the address does not answer.
int connectedTo(const addrinfo& candidate, std::chrono::milliseconds timeout) {
    const int descriptor = socket(candidate.ai_family, candidate.ai_socktype, candidate.ai_protocol);
    if (descriptor < 0) {
        return descriptor;
    }
    const timeval limit = timeValue(timeout);
    setsockopt(descriptor, SOL_SOCKET, SO_RCVTIMEO, &limit, sizeof(limit));
    setsockopt(descriptor, SOL_SOCKET, SO_SNDTIMEO, &limit, sizeof(limit));
    if (connect(descriptor, candidate.ai_addr, candidate.ai_addrlen) == 0) {
        return descriptor;
    }
    close(descriptor);
    return -1;
}

int connectedSocket(const PlainAddress& address, std::chrono::milliseconds timeout) {
    const addrinfo hints{.ai_family = AF_UNSPEC, .ai_socktype = SOCK_STREAM};
    addrinfo* found = nullptr;
    if (getaddrinfo(address.host.c_str(), address.port.c_str(), &hints, &found) != 0) {
        throw noConnection();
    }
    const std::unique_ptr<addrinfo, decltype(&freeaddrinfo)> candidates(found, freeaddrinfo);
    for (const addrinfo* candidate = found; candidate; candidate = candidate->ai_next) {
        const int descriptor = connectedTo(*candidate, timeout);
        if (descriptor >= 0) {
            return descriptor;
        }
    }
    throw noConnection();
}

// One connection, read through a buffer.
class Connection {
public:
    Connection(const PlainAddress& address, std::chrono::milliseconds timeout, const CancellationToken& cancellation)
        : descriptor(connectedSocket(address, timeout)), cancellation(cancellation), buffer(partBytes, '\0') {}

    Connection(const Connection&) = delete;

    ~Connection() {
        close(descriptor);
    }

    void sendAll(std::string_view data) {
        while (!data.empty()) {
            cancellation.throwIfCancelled();
            const ssize_t sent = ::send(descriptor, data.data(), std::min(data.size(), partBytes), MSG_NOSIGNAL);
            if (sent <= 0) {
                throw noConnection();
            }
            data.remove_prefix(sent);
        }
    }

    // At most mostBytes of what comes next; empty when the server has closed the connection.
    std::string_view take(std::size_t mostBytes) {
        cancellation.throwIfCancelled();
        if (unread.empty()) {
            receive();
        }
        const std::string_view part = unread.substr(0, mostBytes);
        unread.remove_prefix(part.size());
        return part;
    }

    // Without its line break.
    std::string takeLine() {
        std::string line;
        while (!line.ends_with('\n')) {
            const std::string_view letter = take(1);
            if (letter.empty() || line.size() > mostHeaderBytes) {
                throw noConnection();
            }
            line += letter;
        }
        line.erase(line.find_last_not_of("\r\n") + 1);
        return line;
    }

private:
    void receive() {
        const ssize_t size = recv(descriptor, buffer.data(), buffer.size(), 0);
        if (size < 0) {
            throw noConnection();
        }
        unread = std::string_view(buffer).substr(0, size);
    }

    const int descriptor;
    const CancellationToken& cancellation;
    std::string buffer;
    std::string_view unread;
};

std::string requestHead(const HttpRequest& request, const PlainAddress& address) {
    std::string method = "GET";
    if (!request.body.empty()) {
        method = "POST";
    }
    std::string head = method + " " + address.path + " HTTP/1.1\r\n";
    head += "Host: " + address.host + ":" + address.port + "\r\nConnection: close\r\n";
    for (const auto& [name, value] : request.headers) {
        head += name + ": " + value + "\r\n";
    }
    if (!request.body.empty()) {
        head += "Content-Length: " + std::to_string(request.body.size()) + "\r\n";
    }
    return head + "\r\n";
}

struct Answer {
    int status = 0;
    std::optional<std::int64_t> bodyBytes;
    bool isChunked = false;
    std::string location;
};

// Zero if the text does not start with a number.
std::int64_t numberIn(std::string_view text, int base = 10) {
    text.remove_prefix(std::min(text.find_first_not_of(' '), text.size()));
    std::int64_t number = 0;
    std::from_chars(text.data(), text.data() + text.size(), number, base);
    return number;
}

std::string lowerCase(std::string text) {
    std::ranges::transform(text, text.begin(), [](unsigned char letter) { return std::tolower(letter); });
    return text;
}

void readHeader(const std::string& line, Answer& answer) {
    const std::size_t colon = line.find(':');
    if (colon == std::string::npos) {
        return;
    }
    const std::string name = lowerCase(line.substr(0, colon));
    std::string value = line.substr(colon + 1);
    value.erase(0, value.find_first_not_of(' '));
    if (name == "content-length") {
        answer.bodyBytes = numberIn(value);
    }
    if (name == "transfer-encoding") {
        answer.isChunked = lowerCase(value).find("chunked") != std::string::npos;
    }
    if (name == "location") {
        answer.location = value;
    }
}

Answer receiveAnswer(Connection& connection) {
    const std::string statusLine = connection.takeLine();
    if (!statusLine.starts_with("HTTP/")) {
        throw noConnection();
    }
    Answer answer{.status = static_cast<int>(numberIn(std::string_view(statusLine).substr(statusLine.find(' '))))};
    std::size_t headerBytes = 0;
    for (std::string line = connection.takeLine(); !line.empty(); line = connection.takeLine()) {
        headerBytes += line.size();
        if (headerBytes > mostHeaderBytes) {
            throw noConnection();
        }
        readHeader(line, answer);
    }
    return answer;
}

void receiveBytes(Connection& connection, std::int64_t count, std::int64_t totalBytes, const BodyReceiver& receive) {
    while (count > 0) {
        const std::string_view part = connection.take(count);
        if (part.empty()) {
            throw noConnection();
        }
        receive(std::as_bytes(std::span(part)), totalBytes);
        count -= part.size();
    }
}

void receiveChunks(Connection& connection, const BodyReceiver& receive) {
    while (true) {
        const std::string sizeLine = connection.takeLine();
        if (sizeLine.empty() || !std::isxdigit(static_cast<unsigned char>(sizeLine.front()))) {
            throw noConnection();
        }
        const std::int64_t size = numberIn(sizeLine, 16);
        if (size == 0) {
            return;
        }
        receiveBytes(connection, size, 0, receive);
        connection.takeLine();
    }
}

void receiveUntilClosed(Connection& connection, const BodyReceiver& receive) {
    for (std::string_view part = connection.take(partBytes); !part.empty(); part = connection.take(partBytes)) {
        receive(std::as_bytes(std::span(part)), 0);
    }
}

void receiveBody(Connection& connection, const Answer& answer, const BodyReceiver& receive) {
    if (answer.isChunked) {
        receiveChunks(connection, receive);
        return;
    }
    if (answer.bodyBytes) {
        receiveBytes(connection, *answer.bodyBytes, *answer.bodyBytes, receive);
        return;
    }
    receiveUntilClosed(connection, receive);
}

bool hasWantedBody(const HttpRequest& request, int status) {
    if (status < 300) {
        return true;
    }
    return request.keepsRefusalBody && status >= 400 && status < 500;
}

bool isRedirect(const Answer& answer) {
    const bool isRedirectStatus = (answer.status >= 301 && answer.status <= 303) || answer.status == 307 || answer.status == 308;
    return isRedirectStatus && !answer.location.empty();
}

// Only to the same site. Only 307 and 308 send the body again.
HttpRequest redirected(HttpRequest request, const Answer& answer) {
    const PlainAddress address = parsedAddress(request.url);
    std::string url = answer.location;
    if (url.starts_with('/')) {
        url = origin(address) + url;
    }
    if (origin(parsedAddress(url)) != origin(address)) {
        throw noConnection();
    }
    request.url = url;
    if (answer.status < 307) {
        request.body.clear();
    }
    return request;
}

Answer exchange(const HttpRequest& request, const BodyReceiver& receive, std::chrono::milliseconds timeout,
                const CancellationToken& cancellation) {
    const PlainAddress address = parsedAddress(request.url);
    Connection connection(address, timeout, cancellation);
    connection.sendAll(requestHead(request, address));
    connection.sendAll(request.body);
    Answer answer = receiveAnswer(connection);
    if (hasWantedBody(request, answer.status)) {
        receiveBody(connection, answer, receive);
    }
    return answer;
}

}

int PlainHttpClient::send(const HttpRequest& request, const BodyReceiver& receive, const CancellationToken& cancellation) {
    cancellation.throwIfCancelled();
    HttpRequest current = request;
    for (int redirects = 0; redirects <= mostRedirects; redirects++) {
        const Answer answer = exchange(current, receive, timeout, cancellation);
        if (!isRedirect(answer)) {
            return answer.status;
        }
        current = redirected(std::move(current), answer);
    }
    throw noConnection();
}

}
