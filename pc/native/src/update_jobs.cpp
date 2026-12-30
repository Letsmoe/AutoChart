#include "update_jobs.hpp"

#include "autochart/mod_update.hpp"
#include "site_requests_of_jobs.hpp"
#include "windows_http_client.hpp"

namespace autochart::pc {

JobAnswer lookForUpdate(const Json& request, const CancellationToken& cancellation, const ProgressCallback&) {
    WindowsHttpClient client;
    const InstalledMod installed{.platform = "pc",
                                 .version = MOD_VERSION,
                                 .gameVersions = {request.at("gameVersion").get<std::string>(), MOD_GAME_VERSION},
                                 .requirements = MOD_REQUIREMENTS};
    const std::optional<ModUpdate> update = UpdateSite(client, siteAddress(request)).newerThan(installed, cancellation);
    if (!update) {
        return {};
    }
    return {.content = {{"update",
                         {{"version", update->version},
                          {"notes", update->notes},
                          {"needsOtherMods", update->needsOtherMods},
                          {"file", update->fileName},
                          {"sha256", update->sha256},
                          {"bytes", update->bytes}}}}};
}

JobAnswer installUpdate(const Json& request, const CancellationToken& cancellation, const ProgressCallback& reportProgress) {
    WindowsHttpClient client;
    const Json& content = request.at("update");
    const ModUpdate update{.version = content.at("version").get<std::string>(),
                           .fileName = content.at("file").get<std::string>(),
                           .sha256 = content.at("sha256").get<std::string>(),
                           .bytes = content.at("bytes").get<std::size_t>()};
    const std::vector<std::byte> package = UpdateSite(client, siteAddress(request)).download(update, cancellation, [&](double fraction) {
        reportProgress("Downloading", fraction);
    });
    cancellation.throwIfCancelled();
    replaceFiles(package, destinationsBelow(package, pathIn(request, "pendingFolder")), pathIn(request, "temporaryFolder"));
    return {};
}

}
