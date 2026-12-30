#include "autochart/mod_update.hpp"

#include "autochart/errors.hpp"
#include "autochart/sha256.hpp"
#include "site_requests.hpp"

#include <monocypher-ed25519.h>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <charconv>
#include <string_view>

namespace autochart {
namespace {

using Json = nlohmann::json;
using Version = std::array<int, 3>;
using Signature = std::array<std::uint8_t, 64>;

constexpr std::size_t maxAnnouncementBytes = 100'000;

constexpr int succeeded = 200;
constexpr int notFound = 404;

// Every byte is written as two hexadecimal digits.
template <std::size_t Size>
constexpr std::array<std::uint8_t, Size> bytesOf(std::string_view digits) {
    std::array<std::uint8_t, Size> bytes{};
    if (digits.size() != 2 * Size) {
        throw UserError("The update is not signed");
    }
    for (std::size_t index = 0; index < Size; index++) {
        const char* start = digits.data() + 2 * index;
        const auto [end, failure] = std::from_chars(start, start + 2, bytes[index], 16);
        if (failure != std::errc() || end != start + 2) {
            throw UserError("The update is not signed");
        }
    }
    return bytes;
}

std::optional<Version> versionOf(const std::string& text) {
    Version numbers{};
    const char* position = text.data();
    const char* const end = text.data() + text.size();
    for (std::size_t index = 0; index < numbers.size(); index++) {
        const std::ptrdiff_t dotLength = index == 0 ? 0 : 1;
        if (dotLength == 1 && (position == end || *position != '.')) {
            return std::nullopt;
        }
        const auto [next, failure] = std::from_chars(position + dotLength, end, numbers[index]);
        if (failure != std::errc() || numbers[index] < 0) {
            return std::nullopt;
        }
        position = next;
    }
    if (position != end) {
        return std::nullopt;
    }
    return numbers;
}

// The signature stands in the first line, for everything after it.
std::string signedContent(const std::string& announcement, const UpdateKey& key) {
    const std::size_t lineEnd = std::min(announcement.find('\n'), announcement.size());
    const Signature signature = bytesOf<std::tuple_size_v<Signature>>(std::string_view(announcement).substr(0, lineEnd));
    std::string content = announcement.substr(std::min(lineEnd + 1, announcement.size()));
    const auto* bytes = reinterpret_cast<const std::uint8_t*>(content.data());
    if (crypto_ed25519_check(signature.data(), key.data(), bytes, content.size()) != 0) {
        throw UserError("The update is not signed");
    }
    return content;
}

bool isFor(const Json& package, const InstalledMod& installed) {
    return package.at("platform") == installed.platform &&
           std::ranges::find(installed.gameVersions, package.at("gameVersion").get<std::string>()) != installed.gameVersions.end();
}

std::optional<ModUpdate> updateIn(const Json& content, const InstalledMod& installed) {
    const std::string version = content.at("version").get<std::string>();
    const Json& packages = content.at("packages");
    const auto package = std::ranges::find_if(packages, [&](const Json& candidate) { return isFor(candidate, installed); });
    if (!isNewerVersion(version, installed.version) || package == packages.end()) {
        return std::nullopt;
    }
    return ModUpdate{
        .version = version,
        .notes = content.at("notes").get<std::string>(),
        .needsOtherMods = package->at("requirements") != installed.requirements,
        .fileName = package->at("file").get<std::string>(),
        .sha256 = package->at("sha256").get<std::string>(),
        .bytes = package->at("bytes").get<std::size_t>(),
    };
}

}

#ifdef AUTOCHART_LOCAL_SITE
const UpdateKey updateKey = bytesOf<32>("03a107bff3ce10be1d70dd18e74bc09967e4d6309ba50d5f1ddc8664125531b8");
#else
const UpdateKey updateKey = bytesOf<32>("2013de80fa618e864fb622cf4ed89334fc5e1f3c92accf94215cd08f77f6ddcf");
#endif

bool isNewerVersion(const std::string& version, const std::string& installed) {
    const std::optional<Version> candidate = versionOf(version);
    const std::optional<Version> current = versionOf(installed);
    return candidate && current && *candidate > *current;
}

std::optional<ModUpdate> readUpdate(const std::string& announcement, const InstalledMod& installed, const UpdateKey& key) {
    const std::string content = signedContent(announcement, key);
    try {
        return updateIn(Json::parse(content), installed);
    } catch (const Json::exception&) {
        throw UserError("The site's answer could not be read");
    }
}

std::optional<ModUpdate> UpdateSite::newerThan(const InstalledMod& installed, const CancellationToken& cancellation) {
    const HttpRequest request{.url = address + "/api/v1/mod/update", .headers = {}, .body = ""};
    const SiteAnswer answer = askSite(client, request, maxAnnouncementBytes, cancellation);
    if (answer.status == notFound) {
        return std::nullopt;
    }
    if (answer.status != succeeded) {
        throwRefused(answer.status);
    }
    const std::string announcement(reinterpret_cast<const char*>(answer.content.data()), answer.content.size());
    return readUpdate(announcement, installed, updateKey);
}

std::vector<std::byte> UpdateSite::download(const ModUpdate& update, const CancellationToken& cancellation,
                                            const std::function<void(double fraction)>& reportProgress) {
    const HttpRequest request{.url = address + "/api/v1/mod/" + update.version + "/" + update.fileName, .headers = {}, .body = ""};
    SiteAnswer answer = askSite(client, request, update.bytes, cancellation, reportProgress);
    if (answer.status != succeeded) {
        throwRefused(answer.status);
    }
    if (sha256(answer.content) != update.sha256) {
        throw UserError("The download is damaged. Try again");
    }
    return std::move(answer.content);
}

}
