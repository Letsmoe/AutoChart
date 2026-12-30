#include "decoration/saber_shelf.hpp"

#include "autochart/errors.hpp"
#include "autochart/path_text.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cctype>
#include <fstream>
#include <iterator>

namespace autochart {
namespace {

using Json = nlohmann::json;
using Bytes = std::span<const unsigned char>;

constexpr unsigned char classicFile[] = {
#embed "../assets/classic.saber"
};
constexpr unsigned char prismFile[] = {
#embed "../assets/prism.saber"
};
constexpr unsigned char twinFile[] = {
#embed "../assets/twin.saber"
};
constexpr unsigned char helixFile[] = {
#embed "../assets/helix.saber"
};
constexpr unsigned char katanaFile[] = {
#embed "../assets/katana.saber"
};
constexpr unsigned char shardsFile[] = {
#embed "../assets/shards.saber"
};
constexpr unsigned char haloFile[] = {
#embed "../assets/halo.saber"
};

// In the order of ownSabers.
constexpr std::array<Bytes, ownSabers.size()> ownFiles{classicFile, prismFile, twinFile, helixFile, katanaFile, shardsFile, haloFile};

constexpr std::array<std::string_view, 4> sourceNames{"game", "level", "own", "site"};
constexpr std::size_t maxIdLength = 64;

std::optional<Json> readJson(const std::filesystem::path& path) {
    std::ifstream file(path);
    const Json content = Json::parse(file, nullptr, false);
    if (!content.is_object()) {
        return std::nullopt;
    }
    return content;
}

std::optional<InstalledSaber> readCredit(const std::filesystem::path& path) {
    const std::optional<Json> credit = readJson(path);
    const std::string id = utf8Text(path.stem());
    if (!credit || !isSaberId(id)) {
        return std::nullopt;
    }
    try {
        return InstalledSaber{.id = id, .title = credit->at("title").get<std::string>(), .maker = credit->at("maker").get<std::string>()};
    } catch (const Json::exception&) {
        return std::nullopt;
    }
}

std::optional<SaberMesh> readFile(const std::filesystem::path& path) {
    std::ifstream file(path, std::ios::binary);
    const std::vector<char> content{std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
    try {
        return readSaber(Bytes(reinterpret_cast<const unsigned char*>(content.data()), content.size()));
    } catch (const UserError&) {
        return std::nullopt;
    }
}

std::optional<SaberMesh> ownMesh(const std::string& id) {
    const auto design = std::ranges::find(ownSabers, id, &OwnSaber::id);
    if (design == ownSabers.end()) {
        return std::nullopt;
    }
    return readSaber(ownFiles.at(static_cast<std::size_t>(design - ownSabers.begin())));
}

SaberChoice recommendedChoice(const std::optional<RecommendedSaber>& recommended) {
    if (!recommended) {
        return {};
    }
    if (recommended->isOwn) {
        return {.source = SaberSource::Own, .id = recommended->id};
    }
    return {.source = SaberSource::Site, .id = recommended->id};
}

SaberChoice readChoice(const Json& stored) {
    const auto source = std::ranges::find(sourceNames, stored.at("source").get<std::string>());
    if (source == sourceNames.end()) {
        return {};
    }
    return {.source = static_cast<SaberSource>(source - sourceNames.begin()), .id = stored.at("id").get<std::string>()};
}

SaberSettings readSettings(const Json& stored) {
    SaberSettings settings{.saber = readChoice(stored), .colors = std::nullopt};
    if (stored.contains("left")) {
        settings.colors = SaberColors{.left = stored.at("left").get<Triple>(), .right = stored.at("right").get<Triple>()};
    }
    return settings;
}

}

bool isSaberId(std::string_view id) {
    return !id.empty() && id.size() <= maxIdLength &&
           std::ranges::all_of(id, [](unsigned char character) { return std::isalnum(character) != 0; });
}

std::vector<InstalledSaber> SaberShelf::installed() const {
    std::vector<InstalledSaber> sabers;
    std::error_code failure;
    for (const auto& entry : std::filesystem::directory_iterator(folder, failure)) {
        if (entry.path().extension() != ".credit") {
            continue;
        }
        const std::optional<InstalledSaber> saber = readCredit(entry.path());
        if (saber && isInstalled(saber->id)) {
            sabers.push_back(*saber);
        }
    }
    std::ranges::sort(sabers, {}, &InstalledSaber::title);
    return sabers;
}

bool SaberShelf::isInstalled(const std::string& id) const {
    std::error_code failure;
    return isSaberId(id) && std::filesystem::exists(saberFile(id), failure);
}

void SaberShelf::install(const InstalledSaber& saber, Bytes file) const {
    if (!isSaberId(saber.id)) {
        throw UserError("This saber cannot be stored");
    }
    readSaber(file);
    std::error_code failure;
    std::filesystem::create_directories(folder, failure);
    std::ofstream(creditFile(saber.id)) << Json{{"title", saber.title}, {"maker", saber.maker}}.dump(-1, ' ', true,
                                                                                                     Json::error_handler_t::replace);
    // The saber counts as installed once it has its name, so it gets it when it is complete.
    const std::filesystem::path unfinished = folder / "unfinished";
    std::ofstream target(unfinished, std::ios::binary);
    target.write(reinterpret_cast<const char*>(file.data()), static_cast<std::streamsize>(file.size()));
    target.close();
    if (target) {
        std::filesystem::rename(unfinished, saberFile(saber.id), failure);
    }
    if (!target || failure) {
        throw UserError("The saber could not be stored. Is the storage full?");
    }
}

void SaberShelf::remove(const std::string& id) const {
    if (!isSaberId(id)) {
        return;
    }
    std::error_code failure;
    std::filesystem::remove(saberFile(id), failure);
    std::filesystem::remove(creditFile(id), failure);
}

std::optional<SaberMesh> SaberShelf::mesh(const SaberChoice& choice, const std::optional<RecommendedSaber>& recommended) const {
    SaberChoice shown = choice;
    if (choice.source == SaberSource::Level) {
        shown = recommendedChoice(recommended);
    }
    if (shown.source == SaberSource::Own) {
        return ownMesh(shown.id);
    }
    if (shown.source == SaberSource::Site && isInstalled(shown.id)) {
        return readFile(saberFile(shown.id));
    }
    return std::nullopt;
}

SaberSettings SaberShelf::settings() const {
    const std::optional<Json> stored = readJson(folder / "choice.json");
    if (!stored) {
        return {};
    }
    try {
        return readSettings(*stored);
    } catch (const Json::exception&) {
        return {};
    }
}

void SaberShelf::setSettings(const SaberSettings& settings) const {
    std::error_code failure;
    std::filesystem::create_directories(folder, failure);
    Json stored{{"source", sourceNames.at(static_cast<std::size_t>(settings.saber.source))}, {"id", settings.saber.id}};
    if (settings.colors) {
        stored["left"] = settings.colors->left;
        stored["right"] = settings.colors->right;
    }
    std::ofstream(folder / "choice.json") << stored;
}

std::filesystem::path SaberShelf::saberFile(const std::string& id) const {
    return folder / (id + ".saber");
}

std::filesystem::path SaberShelf::creditFile(const std::string& id) const {
    return folder / (id + ".credit");
}

}
