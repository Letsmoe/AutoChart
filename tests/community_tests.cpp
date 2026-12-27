#include "autochart/community_levels.hpp"
#include "autochart/errors.hpp"
#include "autochart/level_archive.hpp"
#include "autochart/sha256.hpp"
#include "testing.hpp"

#include <zlib.h>

#include <fstream>
#include <iterator>
#include <map>

using namespace autochart;

namespace {

const std::filesystem::path root = "build/test-work/community";

std::span<const std::byte> bytesOf(const std::string& text) {
    return std::as_bytes(std::span(text));
}

std::string readFile(const std::filesystem::path& path) {
    std::ifstream file(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
}

void append(std::string& target, std::uint32_t number, int size) {
    for (int index = 0; index < size; index++) {
        target.push_back(static_cast<char>(number >> (8 * index)));
    }
}

std::string deflated(const std::string& content) {
    std::string packed(compressBound(content.size()) + 16, '\0');
    z_stream stream{};
    deflateInit2(&stream, Z_BEST_COMPRESSION, Z_DEFLATED, -MAX_WBITS, 8, Z_DEFAULT_STRATEGY);
    stream.next_in = reinterpret_cast<Bytef*>(const_cast<char*>(content.data()));
    stream.avail_in = static_cast<uInt>(content.size());
    stream.next_out = reinterpret_cast<Bytef*>(packed.data());
    stream.avail_out = static_cast<uInt>(packed.size());
    deflate(&stream, Z_FINISH);
    packed.resize(stream.total_out);
    deflateEnd(&stream);
    return packed;
}

struct ZipFile {
    std::string name;
    std::string content;
    bool isDeflated = true;
    // What the directory says if it lies.
    std::optional<std::uint32_t> claimedBytes = std::nullopt;
};

// The fields that a file's own header and its entry in the directory share.
std::string sharedFields(const ZipFile& file, const std::string& packed) {
    std::string fields;
    append(fields, 20, 2);
    append(fields, 0, 2);
    append(fields, file.isDeflated ? 8 : 0, 2);
    append(fields, 0, 4);
    append(fields, crc32(0, reinterpret_cast<const Bytef*>(file.content.data()), static_cast<uInt>(file.content.size())), 4);
    append(fields, packed.size(), 4);
    append(fields, file.claimedBytes.value_or(file.content.size()), 4);
    append(fields, file.name.size(), 2);
    append(fields, 0, 2);
    return fields;
}

std::string zipOf(const std::vector<ZipFile>& files) {
    std::string archive;
    std::string directory;
    for (const ZipFile& file : files) {
        const std::string packed = file.isDeflated ? deflated(file.content) : file.content;
        const std::string fields = sharedFields(file, packed);
        append(directory, 0x02014b50, 4);
        append(directory, 20, 2);
        directory += fields;
        append(directory, 0, 10);
        append(directory, archive.size(), 4);
        directory += file.name;
        append(archive, 0x04034b50, 4);
        archive += fields + file.name + packed;
    }
    const std::size_t directoryStart = archive.size();
    archive += directory;
    append(archive, 0x06054b50, 4);
    append(archive, 0, 4);
    append(archive, files.size(), 2);
    append(archive, files.size(), 2);
    append(archive, directory.size(), 4);
    append(archive, directoryStart, 4);
    append(archive, 0, 2);
    return archive;
}

std::filesystem::path unpackedInto(const std::string& name, const std::string& archive) {
    const std::filesystem::path folder = root / name;
    std::filesystem::remove_all(folder);
    unpackLevel(bytesOf(archive), folder);
    return folder;
}

// Answers with fixed contents by URL, else with 404.
class FixedSite : public HttpClient {
public:
    int send(const HttpRequest& request, const BodyReceiver& receive, const CancellationToken&) override {
        requested.push_back(request.url);
        const auto found = contents.find(request.url);
        if (found == contents.end()) {
            return status;
        }
        receive(bytesOf(found->second), static_cast<std::int64_t>(found->second.size()));
        return 200;
    }

    std::map<std::string, std::string> contents;
    std::vector<std::string> requested;
    int status = 404;
};

const std::string site = "https://site.example";

std::string levelJson(const std::string& id, const std::string& archiveUrl, const std::string& characteristic = "Standard") {
    return R"({"id": ")" + id + R"(", "version": 3, "title": "Night \"Drive\"", "songName": "Night Drive", "songAuthorName": "Someone",
        "songLicence": "CC BY 4.0", "songLicenceUrl": "https://l.example", "songSourceUrl": "", "mapper": "Mia", "durationSeconds": 95.5,
        "difficulties": [{"characteristic": ")" +
           characteristic + R"(", "name": "ExpertPlus", "notes": 800, "notesPerSecond": 8.4},
                         {"characteristic": ")" +
           characteristic + R"(", "name": "Hard", "notes": 300, "notesPerSecond": 3.1},
                         {"characteristic": "Lawless", "name": "Easy", "notes": 1, "notesPerSecond": 0.1}],
        "upvotes": 4, "downvotes": 1, "downloads": 20, "publishedAt": "2026-12-24T10:00:00.000Z",
        "coverUrl": "https://elsewhere.example/a.jpg", "archiveUrl": ")" +
           archiveUrl + R"(", "archiveBytes": 9, "archiveSha256": "00", "somethingNew": true})";
}

}

TEST(sha256MatchesItsPublishedExamples) {
    CHECK(sha256({}) == "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");
    CHECK(sha256(bytesOf("abc")) == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
    CHECK(sha256(bytesOf("abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq")) ==
          "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1");
    CHECK(sha256(bytesOf(std::string(1'000'000, 'a'))) == "cdc76e5c9914fb9281a1c7e284d73e67f1809a48a497200e046d39ccc7112cd0");
}

TEST(levelArchivesAreUnpacked) {
    const std::string chart(100'000, 'n');
    const std::filesystem::path folder =
        unpackedInto("good", zipOf({{"Info.dat", "{}"}, {"Expert.dat", chart}, {"song.egg", "OggS", false}, {"cover.jpg", ""}}));
    CHECK(readFile(folder / "Info.dat") == "{}");
    CHECK(readFile(folder / "Expert.dat") == chart);
    CHECK(readFile(folder / "song.egg") == "OggS");
    CHECK(std::filesystem::exists(folder / "cover.jpg"));
}

TEST(archivesWithForeignFilesAreRefused) {
    for (const char* name : {"../Info.dat", "/sdcard/a.dat", "folder/a.dat", "..\\a.dat", ".hidden.dat", "libmod.so", "a", ""}) {
        CHECK_THROWS(unpackedInto("foreign", zipOf({{"Info.dat", "{}"}, {name, "x"}})), UserError);
        CHECK(!std::filesystem::exists(root / "foreign"));
    }
}

TEST(damagedArchivesAreRefused) {
    const std::string good = zipOf({{"Info.dat", std::string(5000, 'x')}});
    CHECK_THROWS(unpackedInto("damaged", ""), UserError);
    CHECK_THROWS(unpackedInto("damaged", "no zip at all, but long enough to be looked at"), UserError);
    CHECK_THROWS(unpackedInto("damaged", zipOf({{"Expert.dat", "{}"}})), UserError);
    CHECK_THROWS(unpackedInto("damaged", good.substr(10)), UserError);
    CHECK_THROWS(unpackedInto("damaged", zipOf({{"Info.dat", std::string(5000, 'x'), true, 10}})), UserError);
    CHECK_THROWS(unpackedInto("damaged", zipOf({{"Info.dat", "{}", true, 4'000'000'000}})), UserError);
    // Whatever byte is wrong, the unpacker ends with an error or with files.
    for (std::size_t index = 0; index < good.size(); index++) {
        std::string changed = good;
        changed[index] = static_cast<char>(~changed[index]);
        try {
            unpackedInto("changed", changed);
        } catch (const UserError&) {
            continue;
        }
    }
}

TEST(communityLevelsAreReadFromTheSitesAnswer) {
    FixedSite client;
    const std::string url = site + "/api/v1/levels?sort=new&page=2&query=a%26b%20%C3%BC";
    client.contents[url] = R"({"levels": [)" + levelJson("ab1", site + "/api/files/1.zip") + "," +
                           levelJson("../up", site + "/api/files/2.zip") + "," + levelJson("ab3", "https://elsewhere.example/3.zip") + "," +
                           levelJson("ab4", site + "/api/files/4.zip", "OneSaber") + R"(], "hasMore": true})";
    const CommunityPage page = CommunitySite(client, site).search("a&b ü", 2, CancellationToken());
    CHECK(page.hasMore && page.levels.size() == 1);

    const CommunityLevel& level = page.levels.front();
    CHECK(level.title == "Night \"Drive\"" && level.artist == "Someone" && level.downloads == 20);
    CHECK(level.difficulties.size() == 2);
    CHECK(level.difficulties[0].difficulty == Difficulty::Hard && level.difficulties[1].difficulty == Difficulty::ExpertPlus);
    CHECK(level.coverUrl.empty());
    CHECK(communityFolderName(level) == "Community ab1 v3");
    CHECK(mapperText(level) == "Mapped by Mia, 80% like it");
    CHECK(licenceText(level) == "Song licence: CC BY 4.0");
    CHECK(notesText(level.difficulties[0]) == "300 notes, 3.1 per second");
    CHECK(mapperText({.mapper = "Mia"}) == "Mapped by Mia" && licenceText({}).empty());
}

TEST(theDifficultyClosestToThePlayersIsChosen) {
    const CommunityLevel level{.difficulties = {{.difficulty = Difficulty::Normal}, {.difficulty = Difficulty::Expert}}};
    CHECK(closestDifficulty(level, Difficulty::Easy) == 0);
    CHECK(closestDifficulty(level, Difficulty::Hard) == 0);
    CHECK(closestDifficulty(level, Difficulty::Expert) == 1);
    CHECK(closestDifficulty(level, Difficulty::ExpertPlus) == 1);
}

TEST(answersOfAnotherShapeGiveAPlainError) {
    FixedSite client;
    CommunitySite community(client, site);
    const std::string url = site + "/api/v1/levels?sort=new&page=0&query=";
    for (const char* answer : {"", "<html>", "[]", R"({"levels": [{}], "hasMore": false})", R"({"levels": 1})"}) {
        client.contents[url] = answer;
        CHECK_THROWS(community.search("", 0, CancellationToken()), UserError);
    }
    client.contents.clear();
    client.status = 525;
    CHECK_THROWS(community.search("", 0, CancellationToken()), UserError);
}

TEST(downloadedLevelsAreCheckedAndUnpacked) {
    std::filesystem::remove_all(root / "download");
    FixedSite client;
    CommunitySite community(client, site);
    const std::string archive = zipOf({{"Info.dat", "{}"}});
    CommunityLevel level{.id = "x", .archiveUrl = site + "/api/files/x.zip", .archiveSha256 = sha256(bytesOf(archive))};
    client.contents[level.archiveUrl] = archive;
    double progress = 0;
    community.downloadLevel(level, root / "download", CancellationToken(), [&](double fraction) { progress = fraction; });
    CHECK(progress == 1 && readFile(root / "download" / "Info.dat") == "{}");

    std::filesystem::remove_all(root / "download");
    level.archiveSha256 = std::string(64, '0');
    CHECK_THROWS(community.downloadLevel(level, root / "download", CancellationToken(), [](double) {}), UserError);
    CHECK(!std::filesystem::exists(root / "download"));
}

TEST(theLeaderboardOfADifficultyIsRead) {
    FixedSite client;
    CommunitySite community(client, site);
    const CommunityLevel level{.id = "ab1"};
    const std::string url = site + "/api/v1/levels/ab1/leaderboard?characteristic=Standard&difficulty=ExpertPlus";
    client.contents[url] = R"({"stars": 7.4, "playerCount": 30, "places": [
        {"place": 1, "playerName": "Mia", "accuracy": 0.94999, "isBeingChecked": false},
        {"place": 2, "playerName": "Jo", "accuracy": 0.9, "isBeingChecked": true}],
        "own": {"place": 28, "playerName": "Me", "accuracy": 0.5, "isBeingChecked": false}})";
    const LevelBoard board = community.board(level, Difficulty::ExpertPlus, "", CancellationToken());
    CHECK(board.stars == 7.4 && board.places.size() == 2 && board.own->place == 28);
    CHECK(placeText(board.places[0]) == "1. Mia" && accuracyText(board.places[0]) == "94.99%");
    CHECK(accuracyText(board.places[1]) == "90.00%, being checked");

    client.contents[url] = R"({"stars": 7.4, "places": [{}]})";
    CHECK_THROWS(community.board(level, Difficulty::ExpertPlus, "", CancellationToken()), UserError);
    CHECK_THROWS(community.board(level, Difficulty::Hard, "", CancellationToken()), UserError);
}

TEST(theVersionInEachFolderIsRemembered) {
    std::filesystem::create_directories(root);
    const std::filesystem::path file = root / "versions.txt";
    std::filesystem::remove(file);
    const InstalledVersions versions(file);
    const CommunityLevel level{.id = "ab1", .version = 3, .archiveSha256 = std::string(64, 'a')};
    CHECK(versions.hashOf(communityFolderName(level)).empty());
    versions.remember(level);
    versions.remember(level);
    CHECK(versions.hashOf("Community ab1 v3") == std::string(64, 'a'));
    CHECK(versions.hashOf("Community ab1 v4").empty() && versions.hashOf("v3").empty());
    CHECK(std::filesystem::file_size(file) == 64 + 1 + 16 + 1);
}
