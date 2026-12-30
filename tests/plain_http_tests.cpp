#include "autochart/errors.hpp"
#include "autochart/plain_http.hpp"
#include "testing.hpp"

#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>

#include <thread>
#include <vector>

using namespace autochart;

namespace {

// Gives the answers in order, one connection each, on a free port of this computer.
class LocalServer {
public:
    explicit LocalServer(std::vector<std::string> answers) : listener(socket(AF_INET, SOCK_STREAM, 0)) {
        sockaddr_in address{.sin_family = AF_INET, .sin_port = 0, .sin_addr = {htonl(INADDR_LOOPBACK)}, .sin_zero = {}};
        socklen_t size = sizeof(address);
        CHECK(bind(listener, reinterpret_cast<sockaddr*>(&address), size) == 0);
        CHECK(listen(listener, 4) == 0);
        getsockname(listener, reinterpret_cast<sockaddr*>(&address), &size);
        url = "http://localhost:" + std::to_string(ntohs(address.sin_port)) + "/api/v1/levels?sort=new";
        thread = std::thread([this, answers = std::move(answers)] { serve(answers); });
    }

    ~LocalServer() {
        shutdown(listener, SHUT_RDWR);
        thread.join();
        close(listener);
    }

    std::string url;
    std::vector<std::string> requests;

private:
    static bool isComplete(const std::string& request) {
        const std::size_t end = request.find("\r\n\r\n");
        if (end == std::string::npos) {
            return false;
        }
        return !request.starts_with("POST") || request.ends_with("}");
    }

    static std::string requestOn(int connection) {
        std::string request;
        char part[1024];
        ssize_t size = 1;
        while (size > 0 && !isComplete(request)) {
            size = recv(connection, part, sizeof(part), 0);
            request.append(part, std::max<ssize_t>(size, 0));
        }
        return request;
    }

    void serve(const std::vector<std::string>& answers) {
        for (const std::string& answer : answers) {
            const int connection = accept(listener, nullptr, nullptr);
            if (connection < 0) {
                return;
            }
            requests.push_back(requestOn(connection));
            send(connection, answer.data(), answer.size(), MSG_NOSIGNAL);
            close(connection);
        }
    }

    const int listener;
    std::thread thread;
};

struct Received {
    int status = 0;
    std::string body;
    std::int64_t totalBytes = 0;
};

Received exchange(const HttpRequest& request, const CancellationToken& cancellation = CancellationToken()) {
    Received received;
    PlainHttpClient client;
    received.status = client.send(
        request,
        [&received](std::span<const std::byte> part, std::int64_t totalBytes) {
            received.body.append(reinterpret_cast<const char*>(part.data()), part.size());
            received.totalBytes = totalBytes;
        },
        cancellation);
    return received;
}

HttpRequest get(const std::string& url) {
    return {.url = url, .headers = {}, .body = ""};
}

}

TEST(aPlainRequestSendsItsHeadersAndGetsTheBody) {
    LocalServer server({"HTTP/1.1 200 OK\r\nContent-Length: 5\r\n\r\nhello"});
    const Received received = exchange({.url = server.url, .headers = {{"Authorization", "Bearer key"}}, .body = ""});
    CHECK(received.status == 200 && received.body == "hello" && received.totalBytes == 5);
    CHECK(server.requests.front().starts_with("GET /api/v1/levels?sort=new HTTP/1.1\r\n"));
    CHECK(server.requests.front().find("Authorization: Bearer key\r\n") != std::string::npos);
}

TEST(aPlainRequestWithABodyIsPosted) {
    LocalServer server({"HTTP/1.1 201 Created\r\n\r\ndone"});
    const Received received = exchange({.url = server.url, .headers = {}, .body = "{\"playId\":\"a\"}"});
    CHECK(received.status == 201 && received.body == "done" && received.totalBytes == 0);
    CHECK(server.requests.front().starts_with("POST "));
    CHECK(server.requests.front().find("Content-Length: 14\r\n") != std::string::npos);
}

TEST(aChunkedAnswerIsPutTogether) {
    LocalServer server({"HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n3\r\nhel\r\nA\r\nlo, player\r\n0\r\n\r\n"});
    CHECK(exchange(get(server.url)).body == "hello, player");
}

TEST(redirectsStayOnTheSameSite) {
    LocalServer server({"HTTP/1.1 302 Found\r\nLocation: /api/files/a\r\n\r\n", "HTTP/1.1 200 OK\r\n\r\nfile"});
    CHECK(exchange(get(server.url)).body == "file");
    CHECK(server.requests.back().starts_with("GET /api/files/a "));
    LocalServer away({"HTTP/1.1 302 Found\r\nLocation: https://elsewhere.example/a\r\n\r\n"});
    CHECK_THROWS(exchange(get(away.url)), UserError);
}

TEST(onlyLocalhostIsAskedWithoutEncryption) {
    CHECK_THROWS(exchange(get("http://127.0.0.1:1/")), UserError);
    CHECK_THROWS(exchange(get("http://autochart.dev/")), UserError);
    CHECK_THROWS(exchange(get("http://localhost.example:1/")), UserError);
    CHECK_THROWS(exchange(get("https://localhost:1/")), UserError);
}

TEST(aRefusalsBodyIsOnlyReadWhenItIsKept) {
    const std::string refusal = "HTTP/1.1 409 Conflict\r\ncontent-length: 2\r\n\r\nno";
    LocalServer server({refusal, refusal});
    CHECK(exchange(get(server.url)).body.empty());
    const Received received = exchange({.url = server.url, .headers = {}, .body = "", .keepsRefusalBody = true});
    CHECK(received.status == 409 && received.body == "no");
}

TEST(aCutOffAnswerIsNoConnection) {
    LocalServer server(
        {"HTTP/1.1 200 OK\r\nContent-Length: 9\r\n\r\nhalf", "HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n4\r\nha"});
    CHECK_THROWS(exchange(get(server.url)), UserError);
    CHECK_THROWS(exchange(get(server.url)), UserError);
}

TEST(aCancelledPlainRequestStops) {
    CancellationToken cancellation;
    cancellation.cancel();
    CHECK_THROWS(exchange(get("http://localhost:1/"), cancellation), GenerationCancelled);
}

TEST(aSilentSiteTimesOut) {
    const int listener = socket(AF_INET, SOCK_STREAM, 0);
    sockaddr_in address{.sin_family = AF_INET, .sin_port = 0, .sin_addr = {htonl(INADDR_LOOPBACK)}, .sin_zero = {}};
    socklen_t size = sizeof(address);
    CHECK(bind(listener, reinterpret_cast<sockaddr*>(&address), size) == 0);
    CHECK(listen(listener, 1) == 0);
    getsockname(listener, reinterpret_cast<sockaddr*>(&address), &size);
    PlainHttpClient client(std::chrono::milliseconds(100));
    const HttpRequest request = get("http://localhost:" + std::to_string(ntohs(address.sin_port)) + "/");
    CHECK_THROWS(client.send(request, [](std::span<const std::byte>, std::int64_t) {}, CancellationToken()), UserError);
    close(listener);
}
