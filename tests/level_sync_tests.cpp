#include "autochart/account_levels.hpp"
#include "autochart/errors.hpp"
#include "autochart/import_queue.hpp"
#include "autochart/level_archive.hpp"
#include "autochart/level_sync.hpp"
#include "testing.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>

using namespace autochart;

namespace {

const std::filesystem::path root = "build/test-work/level-sync";
const std::string site = "https://site.example";
const std::string token = "secret-token";

void writeFile(const std::filesystem::path& path, const std::string& content) {
    std::filesystem::create_directories(path.parent_path());
    std::ofstream(path, std::ios::binary) << content;
}

std::string readFile(const std::filesystem::path& path) {
    std::ifstream file(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
}

int rankOf(const std::string& difficulty) {
    const std::vector<std::string> names{"Easy", "Normal", "Hard", "Expert", "ExpertPlus"};
    return static_cast<int>(std::ranges::find(names, difficulty) - names.begin()) * 2 + 1;
}

// A level whose chart is the given text. Every difficulty has a stage of its own, all have the same colours.
void writeLevelFolder(const std::filesystem::path& folder, const std::string& songName, const std::string& chart,
                      const std::string& difficulty = "Expert") {
    const nlohmann::json beatmap{
        {"_difficulty", difficulty},
        {"_difficultyRank", rankOf(difficulty)},
        {"_beatmapFilename", difficulty + "Standard.dat"},
        {"_beatmapColorSchemeIdx", 0},
        {"_environmentNameIdx", 0},
    };
    const nlohmann::json info{
        {"_songName", songName},
        {"_songAuthorName", "Artist"},
        {"_beatsPerMinute", 120},
        {"_songTimeOffset", 0},
        {"_songFilename", "song.egg"},
        {"_environmentNames", nlohmann::json::array({difficulty + "Stage"})},
        {"_colorSchemes", nlohmann::json::array({{{"useOverride", true}}})},
        {"_difficultyBeatmapSets",
         nlohmann::json::array({{{"_beatmapCharacteristicName", "Standard"}, {"_difficultyBeatmaps", nlohmann::json::array({beatmap})}}})},
    };
    writeFile(folder / "Info.dat", info.dump());
    writeFile(folder / (difficulty + "Standard.dat"), chart);
    writeFile(folder / "song.egg", "the sound of " + songName);
}

// The end of an Ogg file of the given length.
std::string songOf(char samples) {
    return std::string("OggS") + std::string(2, '\0') + samples + std::string(7, '\0');
}

std::string zipOf(const std::string& songName, const std::string& chart) {
    const std::filesystem::path folder = root / "zipped";
    std::filesystem::remove_all(folder);
    writeLevelFolder(folder, songName, chart);
    return packLevel(folder);
}

std::filesystem::path unzipped(const std::string& archive) {
    const std::filesystem::path folder = root / "unzipped";
    std::filesystem::remove_all(folder);
    unpackLevel(std::as_bytes(std::span(archive)), folder);
    return folder;
}

std::string chartIn(const std::string& archive) {
    return readFile(unzipped(archive) / "ExpertStandard.dat");
}

// Every difficulty with its chart and stage, in the level's order.
std::vector<std::string> difficultiesIn(const std::filesystem::path& folder) {
    const nlohmann::json info = nlohmann::json::parse(readFile(folder / "Info.dat"));
    std::vector<std::string> found;
    for (const nlohmann::json& beatmap : info.at("_difficultyBeatmapSets").at(0).at("_difficultyBeatmaps")) {
        const std::string stage = info.at("_environmentNames").at(beatmap.at("_environmentNameIdx").get<std::size_t>());
        const std::string chart = readFile(folder / beatmap.at("_beatmapFilename").get<std::string>());
        found.push_back(beatmap.at("_difficulty").get<std::string>() + ": " + chart + " on " + stage);
    }
    return found;
}

// An account's levels, kept as the site keeps them.
class LevelServer : public HttpClient {
public:
    struct Stored {
        int revision = 1;
        std::string songName;
        std::string archive;
    };

    int send(const HttpRequest& request, const BodyReceiver& receive, const CancellationToken&) override {
        const std::string levelsAddress = site + "/api/v1/headset/levels";
        if (request.url == site + "/api/v1/headset") {
            return reply(200, R"({"accountName": "Mia", "songs": []})", receive);
        }
        if (request.url == levelsAddress) {
            return reply(listStatus, listing(), receive);
        }
        const std::string rest = request.url.substr(levelsAddress.size() + 1);
        if (request.body.empty()) {
            downloads++;
            return reply(downloadStatus, levels.at(rest).archive, receive);
        }
        if (rest.ends_with("/merged")) {
            return removeMerged(rest.substr(0, rest.find('/')), nlohmann::json::parse(request.body), receive);
        }
        const std::size_t query = rest.find("?basedOn=");
        return take(rest.substr(0, query), std::stoi(rest.substr(query + 9)), request.body, receive);
    }

    void add(const std::string& id, const std::string& songName, const std::string& chart) {
        levels[id] = {1, songName, zipOf(songName, chart)};
    }

    void change(const std::string& id, const std::string& chart) {
        levels.at(id).archive = zipOf(levels.at(id).songName, chart);
        levels.at(id).revision++;
    }

    std::map<std::string, Stored> levels;
    std::string accountId = "mia";
    int uploads = 0;
    int downloads = 0;
    int listStatus = 200;
    int uploadStatus = 200;
    int downloadStatus = 200;
    bool isAnswerLost = false;
    bool keepsMergedLevels = false;

private:
    static int reply(int status, const std::string& content, const BodyReceiver& receive) {
        if (status < 300) {
            receive(std::as_bytes(std::span(content)), static_cast<std::int64_t>(content.size()));
        }
        return status;
    }

    std::string listing() const {
        std::string entries;
        for (const auto& [id, level] : levels) {
            if (!entries.empty()) {
                entries += ",";
            }
            entries += R"({"id": ")" + id + R"(", "revision": )" + std::to_string(level.revision) + R"(, "songName": ")" + level.songName +
                       R"(", "songAuthorName": "Artist", "hasSong": true})";
        }
        return R"({"accountId": ")" + accountId + R"(", "levels": [)" + entries + "]}";
    }

    int removeMerged(const std::string& id, const nlohmann::json& request, const BodyReceiver& receive) {
        if (keepsMergedLevels || !levels.contains(request.at("into")) || levels.at(id).revision != request.at("revision")) {
            return 409;
        }
        levels.erase(id);
        return reply(200, "{}", receive);
    }

    int take(const std::string& id, int basedOn, const std::string& archive, const BodyReceiver& receive) {
        if (uploadStatus != 200) {
            return uploadStatus;
        }
        const auto stored = levels.find(id);
        int revision = 0;
        if (stored != levels.end()) {
            revision = stored->second.revision;
        }
        const bool isRepeated = stored != levels.end() && stored->second.archive == archive;
        if (basedOn != revision && !isRepeated) {
            return 409;
        }
        if (basedOn == revision) {
            uploads++;
            revision++;
            levels[id] = {revision, "Song", archive};
        }
        if (isAnswerLost) {
            isAnswerLost = false;
            throw UserError("No connection");
        }
        return reply(200, R"({"revision": )" + std::to_string(revision) + "}", receive);
    }
};

// Of every level in an account.
using Difficulties = std::set<std::vector<std::string>>;

constexpr SyncSettings both{.isDownloading = true, .isUploading = true};

struct Headset {
    explicit Headset(const std::string& name) : folder(root / name) {
        std::filesystem::remove_all(folder);
        std::filesystem::create_directories(folder / "levels");
    }

    SyncResult sync(const SyncSettings& settings = both) {
        AccountSite account(server, site);
        SyncResult result;
        LevelSync(
            account,
            {.levels = folder / "levels", .journals = folder, .temporary = folder / "temporary", .importJournal = folder / "imports.txt"})
            .run(token, settings, result, CancellationToken(), [](const std::string&) {});
        return result;
    }

    void generate(const std::string& name, const std::string& chart, const std::string& difficulty = "Expert") {
        writeLevelFolder(folder / "levels" / name, "Song", chart, difficulty);
        std::ofstream(folder / "imports.txt", std::ios::app) << "imported " << name << '\n';
    }

    // Each saved as a level of its own, as if they were of different songs.
    void saveApart() {
        const std::filesystem::path first = folder / "levels" / "AutoChart Song Expert" / "song.egg";
        generate("AutoChart Song Expert", "fast");
        generate("AutoChart Song Hard", "slow", "Hard");
        const std::string song = readFile(first);
        std::string otherSong = songOf('b');
        otherSong.resize(song.size(), ' ');
        writeFile(first, otherSong);
        sync();
        writeFile(first, song);
    }

    // The difficulties of each level in the account.
    std::set<std::vector<std::string>> accountDifficulties() const {
        std::set<std::vector<std::string>> found;
        for (const auto& [id, level] : server.levels) {
            found.insert(difficultiesIn(unzipped(level.archive)));
        }
        return found;
    }

    // The charts of all levels on the headset.
    std::multiset<std::string> charts() const {
        std::multiset<std::string> found;
        for (const std::filesystem::directory_entry& level : std::filesystem::directory_iterator(folder / "levels")) {
            found.insert(readFile(level.path() / "ExpertStandard.dat"));
        }
        return found;
    }

    std::multiset<std::string> accountCharts() const {
        std::multiset<std::string> found;
        for (const auto& [id, level] : server.levels) {
            found.insert(chartIn(level.archive));
        }
        return found;
    }

    std::vector<AccountLevel> listed() const {
        return accountLevels(folder, folder / "levels", importedLevelNames(folder / "imports.txt"));
    }

    std::filesystem::path folder;
    LevelServer server;
};

const std::string levelId = "0123456789abcdef0123456789abcdef";

bool isNothing(const SyncResult& result) {
    return result.levelsDownloaded == 0 && result.levelsUploaded == 0 && result.levelsFailed == 0;
}

}

TEST(aPackedLevelUnpacksToTheSameFiles) {
    const std::filesystem::path folder = root / "pack";
    std::filesystem::remove_all(folder);
    writeLevelFolder(folder / "made", "Song", std::string(4000, 'n'));
    writeFile(folder / "made" / "notes.txt", "not a part of the level");
    const std::string archive = packLevel(folder / "made");
    unpackLevel(std::as_bytes(std::span(archive)), folder / "unpacked");

    CHECK(readFile(folder / "unpacked" / "ExpertStandard.dat") == std::string(4000, 'n'));
    CHECK(!std::filesystem::exists(folder / "unpacked" / "notes.txt"));
    CHECK(levelContentHash(folder / "made") == levelContentHash(folder / "unpacked"));
    CHECK(archive.size() < 4000);
}

TEST(generatedLevelsAreSavedOnlyWhenThePlayerWantsIt) {
    Headset headset("upload");
    headset.generate("AutoChart Song Expert", "mine");
    writeLevelFolder(headset.folder / "levels" / "Community 1 v1", "Other", "theirs");

    CHECK(isNothing(headset.sync({})));
    CHECK(headset.server.uploads == 0);
    CHECK(headset.sync().levelsUploaded == 1);
    CHECK(headset.accountCharts() == std::multiset<std::string>{"mine"});
    CHECK(isNothing(headset.sync()));
    CHECK(headset.server.uploads == 1 && headset.server.downloads == 0);
}

TEST(aSiteThatOnlyKeepsSongsIsNoFailure) {
    Headset headset("songs-only");
    headset.generate("AutoChart Song Expert", "mine");
    headset.server.listStatus = 404;

    CHECK(isNothing(headset.sync()));
    CHECK(headset.server.uploads == 0);
    headset.server.listStatus = 200;
    CHECK(headset.sync().levelsUploaded == 1);
}

TEST(levelsOfTheAccountAreInstalledOnce) {
    Headset headset("download");
    headset.server.add(levelId, "Web Song", "from the editor");

    CHECK(headset.sync().levelsDownloaded == 1);
    CHECK(headset.charts() == std::multiset<std::string>{"from the editor"});
    CHECK(!std::filesystem::exists(headset.folder / "temporary"));
    const std::vector<AccountLevel> listed = headset.listed();
    CHECK(listed.size() == 1 && listed[0].songName == "Web Song" && listed[0].difficulties == std::vector{Difficulty::Expert});
    CHECK(isNothing(headset.sync()));
    CHECK(headset.server.downloads == 1 && headset.server.uploads == 0);
}

TEST(theNewerVersionGoesOverWhenOneSideChanged) {
    Headset headset("newer");
    headset.generate("AutoChart Song Expert", "first");
    headset.sync();
    const std::string id = headset.server.levels.begin()->first;

    headset.server.change(id, "edited on the site");
    CHECK(headset.sync().levelsDownloaded == 1);
    CHECK(headset.charts() == std::multiset<std::string>{"edited on the site"});

    const std::filesystem::path installed = headset.listed().at(0).folder;
    writeFile(installed / "ExpertStandard.dat", "changed on the headset");
    CHECK(headset.sync().levelsUploaded == 1);
    CHECK(headset.accountCharts() == std::multiset<std::string>{"changed on the headset"});
    CHECK(isNothing(headset.sync()));
}

TEST(bothVersionsAreKeptWhenBothChanged) {
    Headset headset("conflict");
    headset.generate("AutoChart Song Expert", "first");
    headset.sync();
    const std::string id = headset.server.levels.begin()->first;
    headset.server.change(id, "edited on the site");
    writeFile(headset.folder / "levels" / "AutoChart Song Expert" / "ExpertStandard.dat", "made anew");

    const SyncResult result = headset.sync();

    CHECK(result.levelsUploaded == 1 && result.levelsDownloaded == 1);
    const std::multiset<std::string> versions{"edited on the site", "made anew"};
    CHECK(headset.charts() == versions);
    CHECK(headset.accountCharts() == versions);
    CHECK(isNothing(headset.sync()));
}

TEST(bothVersionsStayWithoutSavingToTheAccount) {
    Headset headset("conflict-without-saving");
    headset.generate("AutoChart Song Expert", "first");
    headset.sync();
    const std::string id = headset.server.levels.begin()->first;
    headset.server.change(id, "edited on the site");
    writeFile(headset.folder / "levels" / "AutoChart Song Expert" / "ExpertStandard.dat", "made anew");

    CHECK(headset.sync({}).levelsDownloaded == 1);
    CHECK((headset.charts() == std::multiset<std::string>{"edited on the site", "made anew"}));
    CHECK(headset.accountCharts() == std::multiset<std::string>{"edited on the site"});
    CHECK(headset.sync().levelsUploaded == 1);
    CHECK(headset.server.levels.size() == 2);
}

TEST(deletedLevelsStayDeletedAndAreKeptOnTheOtherSide) {
    Headset headset("deleted");
    headset.server.add(levelId, "Web Song", "from the editor");
    headset.generate("AutoChart Song Expert", "mine");
    headset.sync();
    CHECK(headset.server.levels.size() == 2);

    std::filesystem::remove_all(headset.listed().at(0).folder);
    CHECK(isNothing(headset.sync()));
    headset.server.change(levelId, "edited after it was deleted on the headset");
    CHECK(isNothing(headset.sync()));
    CHECK(headset.charts() == std::multiset<std::string>{"mine"});
    CHECK(headset.server.levels.size() == 2);

    std::erase_if(headset.server.levels, [](const auto& level) { return level.first != levelId; });
    CHECK(isNothing(headset.sync()));
    CHECK(headset.server.levels.size() == 1);
    CHECK(headset.charts() == std::multiset<std::string>{"mine"});
}

TEST(aLostAnswerMakesNoSecondLevel) {
    Headset headset("lost");
    headset.generate("AutoChart Song Expert", "mine");
    headset.server.isAnswerLost = true;
    CHECK(headset.sync().levelsFailed == 1);

    headset.sync();

    CHECK(headset.server.levels.size() == 1);
    CHECK(headset.charts() == std::multiset<std::string>{"mine"});
    CHECK(isNothing(headset.sync()));

    writeFile(headset.folder / "levels" / "AutoChart Song Expert" / "ExpertStandard.dat", "made anew");
    headset.server.isAnswerLost = true;
    headset.sync();
    headset.sync();
    CHECK(headset.server.levels.size() == 1);
    CHECK(headset.accountCharts() == std::multiset<std::string>{"made anew"});
}

TEST(theDifficultiesOfASongAreSavedAsOneLevel) {
    Headset headset("merge-new");
    headset.generate("AutoChart Song Expert", "fast");
    headset.generate("AutoChart Song Hard", "slow", "Hard");

    CHECK(headset.sync().levelsUploaded == 1);
    CHECK((headset.accountDifficulties() == Difficulties{{"Hard: slow on HardStage", "Expert: fast on ExpertStage"}}));
    CHECK(isNothing(headset.sync()));

    headset.generate("AutoChart Song Easy", "calm", "Easy");
    CHECK(headset.sync().levelsUploaded == 1);
    CHECK((headset.accountDifficulties() ==
           Difficulties{{"Easy: calm on EasyStage", "Hard: slow on HardStage", "Expert: fast on ExpertStage"}}));
    CHECK(isNothing(headset.sync()));
    CHECK(headset.server.uploads == 2 && headset.server.downloads == 0);
}

TEST(levelsThatWereSavedApartBecomeOne) {
    Headset headset("merge-saved");
    headset.saveApart();
    CHECK(headset.server.levels.size() == 2);

    CHECK(headset.sync().levelsUploaded == 1);
    CHECK((headset.accountDifficulties() == Difficulties{{"Hard: slow on HardStage", "Expert: fast on ExpertStage"}}));
    CHECK(isNothing(headset.sync()));
    CHECK(isNothing(headset.sync()));
    CHECK(headset.server.downloads == 0);
}

TEST(aLevelThatTheAccountKeepsAfterMergingIsNotFetched) {
    Headset headset("merge-kept");
    headset.saveApart();
    headset.server.keepsMergedLevels = true;

    CHECK(headset.sync().levelsUploaded == 1);
    CHECK(isNothing(headset.sync()));
    CHECK(headset.server.levels.size() == 2 && headset.server.downloads == 0);
}

TEST(aNewDifficultyJoinsTheLevelThatWasEditedOnTheSite) {
    Headset headset("merge-edited");
    headset.generate("AutoChart Song Expert", "fast");
    headset.sync();
    const std::string id = headset.server.levels.begin()->first;
    headset.server.levels.at(id).songName = "Song";
    headset.server.change(id, "edited");
    headset.sync();
    headset.generate("AutoChart Song Hard", "slow", "Hard");

    CHECK(headset.sync().levelsUploaded == 1);
    CHECK(headset.server.levels.size() == 1 && headset.server.levels.contains(id));
    CHECK((headset.accountDifficulties() == Difficulties{{"Hard: slow on HardStage", "Expert: edited on ExpertStage"}}));
    CHECK(isNothing(headset.sync()));
}

TEST(aMergedLevelThatWasEditedReplacesAllItsFolders) {
    Headset headset("merge-replaced");
    headset.generate("AutoChart Song Expert", "fast");
    headset.generate("AutoChart Song Hard", "slow", "Hard");
    headset.sync();
    LevelServer::Stored& stored = headset.server.levels.begin()->second;
    const std::filesystem::path edited = unzipped(stored.archive);
    writeFile(edited / "HardStandard.dat", "edited");
    stored.archive = packLevel(edited);
    stored.revision++;

    CHECK(headset.sync().levelsDownloaded == 1);
    const std::vector<AccountLevel> listed = headset.listed();
    CHECK(listed.size() == 1 && listed[0].difficulties == (std::vector{Difficulty::Hard, Difficulty::Expert}));
    CHECK(headset.charts().size() == 1);
    CHECK(isNothing(headset.sync()));
}

TEST(theSameDifficultyTwiceAndOtherRecordingsStayApart) {
    Headset headset("merge-apart");
    headset.generate("AutoChart Song Expert", "fast");
    headset.generate("AutoChart Song Expert on Origins", "other");
    headset.generate("AutoChart Song Hard", "slow", "Hard");
    writeFile(headset.folder / "levels" / "AutoChart Song Hard" / "song.egg", songOf('a'));

    CHECK(headset.sync().levelsUploaded == 3);
    CHECK(headset.server.levels.size() == 3);
    CHECK(isNothing(headset.sync()));
}

TEST(aLostAnswerWhileMergingLosesAndDoublesNothing) {
    for (const bool isSaved : {false, true}) {
        Headset headset("merge-lost");
        if (isSaved) {
            headset.saveApart();
        } else {
            headset.generate("AutoChart Song Expert", "fast");
            headset.generate("AutoChart Song Hard", "slow", "Hard");
        }
        headset.server.isAnswerLost = true;
        CHECK(headset.sync().levelsFailed == 1);

        headset.sync();

        CHECK((headset.accountDifficulties() == Difficulties{{"Hard: slow on HardStage", "Expert: fast on ExpertStage"}}));
        CHECK(headset.server.levels.size() == 1);
        CHECK(isNothing(headset.sync()));
        CHECK(headset.server.downloads == 0);
    }
}

TEST(aDeletedDifficultyStaysInTheAccount) {
    Headset headset("merge-deleted");
    headset.generate("AutoChart Song Expert", "fast");
    headset.generate("AutoChart Song Hard", "slow", "Hard");
    headset.sync();

    std::filesystem::remove_all(headset.folder / "levels" / "AutoChart Song Hard");
    writeFile(headset.folder / "levels" / "AutoChart Song Expert" / "ExpertStandard.dat", "faster");
    CHECK(isNothing(headset.sync()));
    CHECK((headset.accountDifficulties() == Difficulties{{"Hard: slow on HardStage", "Expert: fast on ExpertStage"}}));

    headset.generate("AutoChart Song Hard", "slower", "Hard");
    CHECK(headset.sync().levelsUploaded == 1);
    CHECK((headset.accountDifficulties() == Difficulties{{"Hard: slower on HardStage", "Expert: faster on ExpertStage"}}));
}

TEST(aRefusedMergeLeavesEachLevelToItself) {
    Headset headset("merge-refused");
    headset.saveApart();
    headset.server.uploadStatus = 422;
    CHECK(isNothing(headset.sync()));
    headset.server.uploadStatus = 200;

    headset.server.change(headset.server.levels.begin()->first, "edited");
    const SyncResult result = headset.sync();
    CHECK(result.levelsDownloaded == 1 && result.levelsFailed == 0);
    CHECK(headset.charts().contains("edited"));
}

TEST(journalsThatNameASingleFolderAreRead) {
    const std::filesystem::path file = root / "levels-mia.json";
    writeFile(file, R"({"levels": [{"id": "abc", "revision": 2, "folder": "Mine", "hash": "123"}, {"id": "def", "folder": ""}]})");

    const std::vector<SyncedLevel> levels = readLevelJournal(file);

    CHECK(levels.size() == 2 && levels[0].revision == 2 && levels[1].parts.empty());
    CHECK((levels[0].parts == std::vector<LevelPart>{{.folder = "Mine", .hash = "123"}}));
}

TEST(aBrokenDownloadLeavesNoLevelBehind) {
    Headset headset("broken");
    headset.server.add(levelId, "Web Song", "from the editor");
    const std::string whole = headset.server.levels.at(levelId).archive;
    headset.server.levels.at(levelId).archive = whole.substr(0, whole.size() / 2);

    CHECK(headset.sync().levelsFailed == 1);
    CHECK(headset.charts().empty());

    headset.server.levels.at(levelId).archive = whole;
    CHECK(headset.sync().levelsDownloaded == 1);
}

TEST(levelsTheAccountDoesNotTakeAreNotSentAgain) {
    Headset headset("refused");
    headset.generate("AutoChart Song Expert", "mine");
    headset.server.uploadStatus = 507;
    CHECK(headset.sync().isAccountFull);
    headset.server.uploadStatus = 422;
    CHECK(isNothing(headset.sync()));
    headset.server.uploadStatus = 200;
    CHECK(isNothing(headset.sync()));
    CHECK(headset.server.uploads == 0);
}

TEST(aFullAccountIsAskedAgainOnlyOnceThereIsRoom) {
    Headset headset("full");
    headset.server.add(levelId, "Web Song", "from the editor");
    headset.generate("AutoChart Song Expert", "mine");
    headset.server.uploadStatus = 507;
    CHECK(headset.sync().isAccountFull);
    headset.server.uploadStatus = 200;

    CHECK(headset.sync().isAccountFull);
    CHECK(headset.server.uploads == 0);

    headset.server.levels.clear();
    CHECK(headset.sync().levelsUploaded == 1);
}

TEST(anotherAccountStartsAnew) {
    Headset headset("accounts");
    headset.generate("AutoChart Song Expert", "mine");
    headset.sync();
    headset.server.accountId = "noah";
    headset.server.levels.clear();
    CHECK(headset.sync().levelsUploaded == 1);
    headset.server.accountId = "mia";
    headset.server.levels.clear();
    CHECK(isNothing(headset.sync()));
}

TEST(aSongWithALevelFromTheAccountGetsNoneOfItsOwn) {
    Headset headset("queue");
    headset.server.add(levelId, "Web Song", "from the editor");
    headset.sync();
    const std::filesystem::path song = headset.folder / "Songs" / "Artist - Web Song.mp3";
    writeFile(song, "the original file");
    ImportQueue queue(headset.folder / "levels", headset.folder / "imports.txt", {});

    queue.setAccountLevels(headset.listed());
    queue.setSongs({});
    CHECK(queue.entries().size() == 1 && queue.entries()[0].state == ImportState::Ready);
    CHECK(entryTitle(queue.entries()[0]).title == "Web Song");

    queue.setSongs({song});
    CHECK(queue.entries().size() == 1 && queue.entries()[0].song == song);
    CHECK(queue.entries()[0].state == ImportState::Ready && !queue.next());
    CHECK(queue.levelFolder(song) == headset.listed().at(0).folder);

    std::filesystem::remove_all(headset.listed().at(0).folder);
    queue.setAccountLevels(headset.listed());
    queue.setSongs({song});
    CHECK(queue.entries().size() == 1 && queue.entries()[0].state == ImportState::Removed);
    queue.request(song);
    queue.setSongs({song});
    CHECK(queue.next() == song);
}

TEST(theSyncSaysWhatWentWhichWay) {
    const SyncResult nothing;
    CHECK(syncText(nothing, both) == "Everything is up to date");
    CHECK(syncText(nothing, {}) == "Nothing new to get. Saving to account is off");
    CHECK(syncText(nothing, {.isDownloading = false, .isUploading = false}) == "Nothing is synced: both switches are off");
    CHECK(syncText({.downloaded = 2, .levelsDownloaded = 1}, {}) == "Got 2 songs and 1 level. Saving to account is off");
    CHECK(syncText({.levelsUploaded = 2}, both) == "Saved 2 levels. Everything is up to date");
    CHECK(syncText({.levelsFailed = 1}, both) == "1 level could not be transferred. Trying again later");
}
