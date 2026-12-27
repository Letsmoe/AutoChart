#pragma once

#include "autochart/community_levels.hpp"
#include "autochart/http_client.hpp"
#include "decoration/saber_shelf.hpp"

namespace autochart {

// A saber that somebody published on the site.
struct SiteSaber {
    std::string id;
    std::string title;
    std::string description;
    std::string maker;
    int downloads = 0;
    std::string modelUrl;
    std::string modelSha256;
};

struct SiteSaberPage {
    std::vector<SiteSaber> sabers;
    bool hasMore = false;
};

// The site's API for sabers. Throws UserError for every failure, and GenerationCancelled.
class SaberSite {
public:
    // Files are only taken from the same address.
    explicit SaberSite(HttpClient& client, std::string address = communityAddress) : client(client), address(std::move(address)) {}

    // The newest first. An empty query finds all sabers.
    SiteSaberPage search(const std::string& query, int page, const CancellationToken& cancellation);
    void download(const SiteSaber& saber, const SaberShelf& shelf, const CancellationToken& cancellation,
                  const DownloadProgress& reportProgress);

private:
    HttpClient& client;
    std::string address;
};

}
