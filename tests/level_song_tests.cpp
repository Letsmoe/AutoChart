#include "autochart/errors.hpp"
#include "autochart/level_songs.hpp"
#include "testing.hpp"

#include <nlohmann/json.hpp>

#include <fstream>

using namespace autochart;

namespace {

using Json = nlohmann::json;

const std::filesystem::path root = "build/test-work/level-songs";
const std::filesystem::path level = root / "123 (Some map)";
const std::filesystem::path songs = root / "Songs";

void startWith(const Json& info) {
    std::filesystem::remove_all(root);
    std::filesystem::create_directories(level);
    std::ofstream(level / "music.egg") << "song";
    std::ofstream(level / "front.jpg") << "cover";
    std::ofstream(level / "Info.dat") << info.dump();
}

Json olderInfo() {
    const Json twoSabers{{"_beatmapCharacteristicName", "Standard"},
                         {"_difficultyBeatmaps", {{{"_difficulty", "ExpertPlus"}}, {{"_difficulty", "Hard"}}}}};
    const Json oneSaber{{"_beatmapCharacteristicName", "OneSaber"}, {"_difficultyBeatmaps", {{{"_difficulty", "Easy"}}}}};
    return {{"_songName", "Title"},
            {"_songAuthorName", "Someone"},
            {"_songFilename", "music.egg"},
            {"_coverImageFilename", "front.jpg"},
            {"_difficultyBeatmapSets", {oneSaber, twoSabers}}};
}

}

TEST(olderLevelsTellTheirDifficulties) {
    startWith(olderInfo());
    const LevelContent content = readLevelContent(level);
    CHECK(content.title == "Title" && content.artist == "Someone");
    CHECK(content.song == level / "music.egg" && content.cover == level / "front.jpg");
    CHECK((content.difficulties == std::vector{Difficulty::Hard, Difficulty::ExpertPlus}));
    CHECK(existingDifficultiesText(content.difficulties) == "This map has Hard, Expert+");
    CHECK(existingDifficultiesText({}).empty());
}

TEST(newerLevelsTellTheirDifficulties) {
    const Json beatmaps{{{"characteristic", "Standard"}, {"difficulty", "Normal"}},
                        {{"characteristic", "Lawless"}, {"difficulty", "Easy"}}};
    startWith({{"version", "4.0.1"},
               {"song", {{"title", "New"}, {"author", ""}}},
               {"audio", {{"songFilename", "music.egg"}}},
               {"coverImageFilename", "missing.png"},
               {"difficultyBeatmaps", beatmaps}});
    const LevelContent content = readLevelContent(level);
    CHECK((content.difficulties == std::vector{Difficulty::Normal}));
    CHECK(content.cover.empty());
    CHECK(takeSong(level, songs) == songs / "New.egg");
}

TEST(takingASongLeavesTheLevelAlone) {
    startWith(olderInfo());
    CHECK(takeSong(level, songs) == songs / "Someone - Title.egg");
    CHECK(std::filesystem::exists(songs / "Someone - Title.jpg"));
    CHECK(std::filesystem::exists(level / "music.egg") && std::filesystem::exists(level / "front.jpg"));
    CHECK(takeSong(level, songs) == songs / "Someone - Title.egg");
}

TEST(brokenLevelsHaveNoSongToTake) {
    startWith(Json::array());
    CHECK_THROWS(takeSong(level, songs), UserError);
    std::ofstream(level / "Info.dat") << "not json";
    CHECK_THROWS(takeSong(level, songs), UserError);
    startWith({{"_songName", "Title"}, {"_songFilename", "../music.egg"}});
    CHECK_THROWS(takeSong(level, songs), UserError);
}
