#include "decoration/site_sabers.hpp"

#include "autochart/errors.hpp"
#include "autochart/sha256.hpp"
#include "site_requests.hpp"

#include <nlohmann/json.hpp>

namespace autochart {
namespace {

using Json = nlohmann::json;
using Content = std::vector<std::byte>;

constexpr std::size_t maxAnswerBytes = 1'000'000;

Content fetch(HttpClient& client, const std::string& url, std::size_t maxBytes, const CancellationToken& cancellation,
              const DownloadProgress& reportProgress) {
    SiteAnswer answer = askSite(client, {.url = url, .headers = {}, .body = ""}, maxBytes, cancellation, reportProgress);
    if (answer.status == 404) {
        throw UserError("This saber is no longer on the site");
    }
    if (answer.status != 200) {
        throwRefused(answer.status);
    }
    return std::move(answer.content);
}

SiteSaber readEntry(const Json& entry) {
    return {
        .id = entry.at("id").get<std::string>(),
        .title = entry.at("title").get<std::string>(),
        .description = entry.at("description").get<std::string>(),
        .maker = entry.at("maker").get<std::string>(),
        .downloads = entry.at("downloads").get<int>(),
        .modelUrl = entry.at("modelUrl").get<std::string>(),
        .modelSha256 = entry.at("modelSha256").get<std::string>(),
    };
}

SiteSaberPage readPage(const Content& answer, const std::string& filesAddress) {
    const char* text = reinterpret_cast<const char*>(answer.data());
    const Json page = Json::parse(text, text + answer.size());
    SiteSaberPage result{.sabers = {}, .hasMore = page.at("hasMore").get<bool>()};
    for (const Json& entry : page.at("sabers")) {
        SiteSaber saber = readEntry(entry);
        if (isSaberId(saber.id) && saber.modelUrl.starts_with(filesAddress)) {
            result.sabers.push_back(std::move(saber));
        }
    }
    return result;
}

}

SiteSaberPage SaberSite::search(const std::string& query, int page, const CancellationToken& cancellation) {
    const std::string url = address + "/api/v1/sabers?sort=new&page=" + std::to_string(page) + "&query=" + urlEncoded(query);
    const Content answer = fetch(client, url, maxAnswerBytes, cancellation, ignoreProgress);
    try {
        return readPage(answer, address + "/api/files/");
    } catch (const Json::exception&) {
        throw UserError("The site's answer could not be read");
    }
}

void SaberSite::download(const SiteSaber& saber, const SaberShelf& shelf, const CancellationToken& cancellation,
                         const DownloadProgress& reportProgress) {
    const Content file = fetch(client, saber.modelUrl, maxSaberBytes, cancellation, reportProgress);
    if (sha256(file) != saber.modelSha256) {
        throw UserError("The download is damaged. Try again");
    }
    cancellation.throwIfCancelled();
    shelf.install({.id = saber.id, .title = saber.title, .maker = saber.maker},
                  std::span(reinterpret_cast<const unsigned char*>(file.data()), file.size()));
}

}
