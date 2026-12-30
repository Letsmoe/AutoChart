#include "saber_jobs.hpp"

#include "decoration/site_sabers.hpp"
#include "site_requests_of_jobs.hpp"
#include "windows_http_client.hpp"

namespace autochart::pc {

JobAnswer searchSabers(const Json& request, const CancellationToken& cancellation, const ProgressCallback&) {
    WindowsHttpClient client;
    SaberSite site(client, siteAddress(request));
    const SiteSaberPage page = site.search(request.at("query").get<std::string>(), request.at("page").get<int>(), cancellation);
    Json sabers = Json::array();
    for (const SiteSaber& saber : page.sabers) {
        sabers.push_back({{"id", saber.id},
                          {"title", saber.title},
                          {"maker", saber.maker},
                          {"downloads", saber.downloads},
                          {"modelUrl", saber.modelUrl},
                          {"modelSha256", saber.modelSha256}});
    }
    return {.content = {{"sabers", sabers}, {"hasMore", page.hasMore}}, .samples = {}};
}

JobAnswer installSaber(const Json& request, const CancellationToken& cancellation, const ProgressCallback& reportProgress) {
    WindowsHttpClient client;
    SaberSite site(client, siteAddress(request));
    const Json& content = request.at("saber");
    const SiteSaber saber{.id = content.at("id").get<std::string>(),
                          .title = content.at("title").get<std::string>(),
                          .description = "",
                          .maker = content.at("maker").get<std::string>(),
                          .modelUrl = content.at("modelUrl").get<std::string>(),
                          .modelSha256 = content.at("modelSha256").get<std::string>()};
    site.download(saber, SaberShelf(pathIn(request, "folder")), cancellation,
                  [&](double fraction) { reportProgress("Downloading", fraction); });
    return {};
}

}
