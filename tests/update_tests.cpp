#include "autochart/errors.hpp"
#include "autochart/mod_update.hpp"
#include "autochart/sha256.hpp"
#include "site_requests.hpp"
#include "testing.hpp"
#include "zip_files.hpp"

#include <monocypher-ed25519.h>

#include <fstream>
#include <iterator>
#include <numeric>

using namespace autochart;
namespace fs = std::filesystem;

namespace {

const fs::path root = "build/test-work/updates";
const InstalledMod installed{
    .platform = "quest", .version = "0.2.0", .gameVersions = {"1.45.3_30054"}, .requirements = "bsml ^0.6.5, songcore ^1.3.5"};

struct KeyPair {
    std::array<std::uint8_t, 64> secret{};
    UpdateKey open{};
};

KeyPair testKeys() {
    std::array<std::uint8_t, 32> seed{};
    std::iota(seed.begin(), seed.end(), std::uint8_t{0});
    KeyPair keys;
    crypto_ed25519_key_pair(keys.secret.data(), keys.open.data(), seed.data());
    return keys;
}

std::string signedText(const std::string& content) {
    std::array<std::uint8_t, 64> signature{};
    crypto_ed25519_sign(signature.data(), testKeys().secret.data(), reinterpret_cast<const std::uint8_t*>(content.data()), content.size());
    std::string text;
    for (const std::uint8_t byte : signature) {
        constexpr const char* digits = "0123456789abcdef";
        text += digits[byte / 16];
        text += digits[byte % 16];
    }
    return text + "\n" + content;
}

std::string announcement(const std::string& version, const std::string& gameVersion = "1.45.3_30054",
                         const std::string& requirements = "bsml ^0.6.5, songcore ^1.3.5") {
    return R"({"version": ")" + version + R"(", "notes": "New stages", "packages": [
        {"platform": "pc", "gameVersion": "1.47.0", "requirements": "", "file": "AutoChart-PC.zip", "sha256": "11", "bytes": 1},
        {"platform": "quest", "gameVersion": ")" +
           gameVersion + R"(", "requirements": ")" + requirements + R"(", "file": "AutoChart.qmod", "sha256": "22", "bytes": 2}]})";
}

std::optional<ModUpdate> updateFrom(const std::string& content) {
    return readUpdate(signedText(content), installed, testKeys().open);
}

std::string contentOf(const fs::path& path) {
    std::ifstream file(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
}

void write(const fs::path& path, const std::string& content) {
    fs::create_directories(path.parent_path());
    std::ofstream(path, std::ios::binary) << content;
}

fs::path emptyFolder(const std::string& name) {
    fs::remove_all(root / name);
    fs::create_directories(root / name);
    return root / name;
}

// A package whose files have their names as content.
std::string questPackage(const fs::path& modData) {
    const std::string manifest = R"({"modFiles": [], "lateModFiles": ["libautochart.so"], "libraryFiles": ["libonnxruntime.so"],
        "fileCopies": [{"name": "cover.png", "destination": ")" +
                                 (modData / "Mods/AutoChart/cover.png").string() + R"("}]})";
    return zipOf({{"mod.json", manifest},
                  {"libautochart.so", "libautochart.so"},
                  {"libonnxruntime.so", "libonnxruntime.so"},
                  {"cover.png", "cover.png"}});
}

class PackageServer : public HttpClient {
public:
    int send(const HttpRequest& request, const BodyReceiver& receive, const CancellationToken&) override {
        url = request.url;
        receive(std::as_bytes(std::span(content)), static_cast<std::int64_t>(content.size()));
        return 200;
    }

    std::string content;
    std::string url;
};

}

TEST(versionsAreComparedByTheirNumbers) {
    CHECK(isNewerVersion("0.10.0", "0.9.1") && isNewerVersion("1.0.0", "0.99.99") && isNewerVersion("0.2.1", "0.2.0"));
    CHECK(!isNewerVersion("0.2.0", "0.2.0") && !isNewerVersion("0.1.9", "0.2.0"));
    CHECK(!isNewerVersion("", "0.2.0") && !isNewerVersion("1.0", "0.2.0") && !isNewerVersion("1.0.0-beta", "0.2.0"));
    CHECK(!isNewerVersion("1.0.-1", "0.2.0") && !isNewerVersion("../1", "0.2.0"));
}

TEST(aNewerVersionIsOffered) {
    const std::optional<ModUpdate> update = updateFrom(announcement("0.3.0"));
    CHECK(update && update->version == "0.3.0" && update->notes == "New stages" && !update->needsOtherMods);
    CHECK(update->fileName == "AutoChart.qmod" && update->sha256 == "22" && update->bytes == 2);
    CHECK(!updateFrom(announcement("0.2.0")) && !updateFrom(announcement("0.1.0")));
    CHECK(!updateFrom(announcement("0.3.0", "1.50.0_1")));
    CHECK(updateFrom(announcement("0.3.0", "1.45.3_30054", "bsml ^0.7.0"))->needsOtherMods);
}

TEST(onlySignedUpdatesAreRead) {
    const std::string good = signedText(announcement("0.3.0"));
    std::string changed = good;
    changed.replace(changed.find("0.3.0"), 5, "0.4.0");
    CHECK_THROWS(readUpdate(changed, installed, testKeys().open), UserError);
    CHECK_THROWS(readUpdate(announcement("0.3.0"), installed, testKeys().open), UserError);
    CHECK_THROWS(readUpdate("", installed, testKeys().open), UserError);
    CHECK_THROWS(readUpdate(good.substr(0, 128), installed, testKeys().open), UserError);
    // The mod's own key.
    CHECK_THROWS(readUpdate(good, installed, updateKey), UserError);
}

TEST(onlyTheSignedFileIsTaken) {
    PackageServer server;
    server.content = "the package";
    ModUpdate update{.version = "0.3.0",
                     .notes = "",
                     .fileName = "AutoChart.qmod",
                     .sha256 = sha256(std::as_bytes(std::span(server.content))),
                     .bytes = server.content.size()};
    UpdateSite site(server, "https://site.example");
    CHECK(site.download(update, CancellationToken(), ignoreProgress).size() == server.content.size());
    CHECK(server.url == "https://site.example/api/v1/mod/0.3.0/AutoChart.qmod");
    server.content = "a different";
    CHECK_THROWS(site.download(update, CancellationToken(), ignoreProgress), UserError);
    server.content = "a longer file than the signed one";
    CHECK_THROWS(site.download(update, CancellationToken(), ignoreProgress), UserError);
}

TEST(aQuestPackageReplacesTheMod) {
    const fs::path modData = emptyFolder("quest");
    write(modData / "Modloader/mods/libautochart.so", "old");
    write(modData / "Modloader/mods/libother.so", "other");
    const std::string package = questPackage(modData);
    const auto bytes = std::as_bytes(std::span(package));
    replaceFiles(bytes, questDestinations(bytes, modData), modData / "work");
    CHECK(contentOf(modData / "Modloader/mods/libautochart.so") == "libautochart.so");
    CHECK(contentOf(modData / "Modloader/libs/libonnxruntime.so") == "libonnxruntime.so");
    CHECK(contentOf(modData / "Mods/AutoChart/cover.png") == "cover.png");
    CHECK(contentOf(modData / "Modloader/mods/libother.so") == "other" && !fs::exists(modData / "work"));
}

TEST(aFailedUpdateLeavesTheOldFiles) {
    const fs::path folder = emptyFolder("failed");
    write(folder / "a", "old");
    // A folder with something in it is in the way.
    write(folder / "work-blocker", "a file where a folder should be");
    const std::string archive = zipOf({{"a", "new"}, {"b", "new"}, {"c", "new"}});
    const FileDestinations destinations{{"a", folder / "a"}, {"b", folder / "b"}, {"c", folder / "work-blocker" / "c"}};
    CHECK_THROWS(replaceFiles(std::as_bytes(std::span(archive)), destinations, folder / "work"), UserError);
    CHECK(contentOf(folder / "a") == "old" && !fs::exists(folder / "b"));
}

TEST(anUpdateStaysInItsFolders) {
    const fs::path folder = emptyFolder("escape");
    const std::string archive = zipOf({{"../outside", "x"}});
    CHECK_THROWS(destinationsBelow(std::as_bytes(std::span(archive)), folder), UserError);
    const std::string package = questPackage("/data/elsewhere");
    CHECK_THROWS(questDestinations(std::as_bytes(std::span(package)), folder), UserError);
}

TEST(theModManagersCopyFollows) {
    const fs::path folder = emptyFolder("packages");
    const std::string package = questPackage(folder);
    const auto bytes = std::as_bytes(std::span(package));
    const ModUpdate update{.version = "0.3.0"};
    refreshPackageCopy(bytes, update, folder / "copies", folder / "work");
    CHECK(!fs::exists(folder / "copies"));
    write(folder / "copies/autochart_v0.2.0/mod.json", "{}");
    write(folder / "copies/bsml_v0.6.5/mod.json", "{}");
    refreshPackageCopy(bytes, update, folder / "copies", folder / "work");
    CHECK(!fs::exists(folder / "copies/autochart_v0.2.0") && fs::exists(folder / "copies/bsml_v0.6.5"));
    CHECK(contentOf(folder / "copies/autochart_v0.3.0/cover.png") == "cover.png");
}
