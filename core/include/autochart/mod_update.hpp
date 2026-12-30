#pragma once

#include "autochart/http_client.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <vector>

// Newer versions of the mod itself. The site only passes them on: what scripts/make_update.py signed is trusted, whoever
// sends it.
namespace autochart {

// The public half of the key that signs updates.
using UpdateKey = std::array<std::uint8_t, 32>;

// Builds for a site on this computer trust the key of the tests instead.
extern const UpdateKey updateKey;

struct InstalledMod {
    // "quest" or "pc".
    std::string platform;
    std::string version;
    // Those that an update may be made for.
    std::vector<std::string> gameVersions;
    // The other mods it needs, as scripts/make_update.py writes them.
    std::string requirements;
};

struct ModUpdate {
    std::string version;
    // One line for the player. Empty if there is nothing to say.
    std::string notes;
    // Then it cannot be installed from within the game.
    bool needsOtherMods = false;
    std::string fileName;
    std::string sha256;
    std::size_t bytes = 0;
};

// Such as "0.10.0" after "0.9.1". False for anything that is no version.
bool isNewerVersion(const std::string& version, const std::string& installed);

// Nothing unless the announcement has a newer version for this mod. Throws UserError if it is not signed with the key.
std::optional<ModUpdate> readUpdate(const std::string& announcement, const InstalledMod& installed, const UpdateKey& key);

class UpdateSite {
public:
    UpdateSite(HttpClient& client, std::string address) : client(client), address(std::move(address)) {}

    std::optional<ModUpdate> newerThan(const InstalledMod& installed, const CancellationToken& cancellation);
    // Throws UserError unless it is the file that was signed.
    std::vector<std::byte> download(const ModUpdate& update, const CancellationToken& cancellation,
                                    const std::function<void(double fraction)>& reportProgress);

private:
    HttpClient& client;
    std::string address;
};

// By their names in the archive.
using FileDestinations = std::map<std::string, std::filesystem::path>;

// Puts files of the archive where they belong. If one cannot be replaced, the ones before get their old content back and
// a UserError is thrown. The work folder has to be on the same drive, and is empty before and gone afterwards.
void replaceFiles(std::span<const std::byte> archive, const FileDestinations& destinations, const std::filesystem::path& workFolder);

// Every file of the archive, below the folder.
FileDestinations destinationsBelow(std::span<const std::byte> archive, const std::filesystem::path& folder);

// Where the mod's package for the Quest wants its files. The folder is that of all mods' data.
FileDestinations questDestinations(std::span<const std::byte> package, const std::filesystem::path& modDataFolder);

// ModsBeforeFriday keeps an unpacked copy of each mod it installed, and reads the version from there. Replaces the copy if
// there is one.
void refreshPackageCopy(std::span<const std::byte> package, const ModUpdate& update, const std::filesystem::path& packageFolder,
                        const std::filesystem::path& workFolder);

}
