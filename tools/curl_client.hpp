#pragma once

#include "autochart/errors.hpp"
#include "autochart/http_client.hpp"
#include "ffmpeg_decoder.hpp"

#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>

namespace autochart {

// Requests with the curl program. Everything secret goes through files, not the command line.
class CurlClient : public HttpClient {
public:
    explicit CurlClient(std::filesystem::path scratch) : scratch(std::move(scratch)) {
        std::filesystem::create_directories(this->scratch);
    }

    int send(const HttpRequest& request, const BodyReceiver& receive, const CancellationToken&) override {
        std::ofstream headers(scratch / "headers");
        for (const auto& [name, value] : request.headers) {
            headers << name << ": " << value << '\n';
        }
        headers.close();
        std::string command = "curl -s -w '%{http_code}' -o " + quotedFile("answer") + " -H @" + quotedFile("headers");
        if (!request.body.empty()) {
            std::ofstream(scratch / "body", std::ios::binary) << request.body;
            command += " --data-binary @" + quotedFile("body");
        }
        std::filesystem::remove(scratch / "answer");
        const std::string status = outputOf(command + " " + shellQuoted(request.url));
        if (status.empty()) {
            throw UserError("No connection");
        }
        deliver(std::stoi(status), request, receive);
        return std::stoi(status);
    }

private:
    std::string quotedFile(const std::string& name) const {
        return shellQuoted((scratch / name).string());
    }

    void deliver(int status, const HttpRequest& request, const BodyReceiver& receive) const {
        std::ifstream answer(scratch / "answer", std::ios::binary);
        const bool isKeptRefusal = request.keepsRefusalBody && status >= 400 && status < 500;
        if ((status >= 300 && !isKeptRefusal) || !answer) {
            return;
        }
        const std::string content{std::istreambuf_iterator<char>(answer), std::istreambuf_iterator<char>()};
        receive(std::as_bytes(std::span(content)), static_cast<std::int64_t>(content.size()));
    }

    std::filesystem::path scratch;
};

}
