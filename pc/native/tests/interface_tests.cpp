// Run from the project root, with the songs that pc/scripts/test-native.sh makes.
#include "autochart/path_text.hpp"
#include "autochart/vorbis_writer.hpp"
#include "autochart/weighted_draw.hpp"
#include "library_client.hpp"
#include "testing.hpp"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <random>

namespace fs = std::filesystem;
using autochart::utf8Path;
using autochart::utf8Text;
using client::Json;

namespace {

const fs::path root = "build/pc/test-work";
const fs::path levels = root / "CustomLevels";
const fs::path songs = "build/pc/test-songs";
// Holds letters that no single code page of Windows has together.
const std::string songName = "Bj\xc3\xb6rk \xe6\x97\xa5\xe6\x9c\xac - Se\xc3\xb1or \xd0\x96";

void startEmpty() {
    fs::remove_all(root);
    fs::create_directories(levels);
}

// Clicks every half second over a quiet tone.
autochart::StereoAudio clickTrack(double seconds) {
    constexpr int sampleRate = 44100;
    autochart::StereoAudio audio{.sampleRate = sampleRate, .channelCount = 2, .left = {}, .right = {}};
    for (int index = 0; index < static_cast<int>(seconds * sampleRate); index++) {
        const int sinceClick = index % (sampleRate / 2);
        const float loudness = std::exp(-static_cast<float>(sinceClick) / 400) + 0.05f;
        const float sample = 0.7f * loudness * std::sin(0.13f * static_cast<float>(sinceClick));
        audio.left.push_back(sample);
        audio.right.push_back(sample);
    }
    return audio;
}

fs::path clickSong(double seconds) {
    const fs::path song = root / utf8Path(songName + ".ogg");
    autochart::writeVorbisFile(clickTrack(seconds), song, autochart::CancellationToken());
    return song;
}

Json generation(const fs::path& song, const std::string& levelName) {
    return Json{{"song", utf8Text(song)},
                {"levelFolder", utf8Text(levels / utf8Path(levelName))},
                {"modelFolder", "models/beat-saber"},
                {"temporaryFolder", utf8Text(root / "tmp")},
                {"defaultCover", "assets/cover.png"},
                {"difficulty", "Hard"},
                {"seed", 7}};
}

Json readJson(const fs::path& path) {
    std::ifstream file(path);
    return Json::parse(file);
}

struct OpenQueue {
    OpenQueue() {
        const Json request{{"levelsFolder", utf8Text(levels)}, {"journal", utf8Text(root / "imports.txt")}, {"difficulty", "Hard"}};
        queue = autochart_queue_open(request.dump().c_str(), nullptr);
    }
    OpenQueue(const OpenQueue&) = delete;
    ~OpenQueue() {
        autochart_queue_close(queue);
    }

    Json send(const Json& command) const {
        return Json::parse(client::takenText(autochart_queue_send(queue, command.dump().c_str(), nullptr)));
    }

    AutoChartQueue* queue;
};

}

TEST(theLibraryTellsItsChoices) {
    CHECK(autochart_interface_version() == AUTOCHART_INTERFACE_VERSION);
    const Json description = Json::parse(client::takenText(autochart_describe()));
    CHECK(description.at("difficulties").size() == 5);
    CHECK(description.at("densities").size() == 5 && description.at("densities")[2] == 2.82);
    CHECK(description.at("stages").size() == 13);
    CHECK((description.at("extras") == Json{"arcs", "chains", "bombs", "walls", "lights"}));
}

TEST(wrongCallsGiveErrorsAndNoCrash) {
    char* error = nullptr;
    CHECK(autochart_job_start("dance", "{}", &error) == nullptr);
    CHECK(client::takenText(error) == "There is no job called dance.");
    CHECK(autochart_job_start("generate", "not json", nullptr) == nullptr);
    CHECK(autochart_job_start(nullptr, nullptr, &error) == nullptr);
    CHECK(client::takenText(error) == "A text is missing.");
    CHECK(autochart_job_poll(nullptr, nullptr, nullptr) == AUTOCHART_JOB_FAILED);
    CHECK(autochart_job_result(nullptr) == nullptr);
    CHECK(autochart_queue_send(nullptr, "{}", nullptr) == nullptr);
    autochart_job_cancel(nullptr);
    autochart_job_release(nullptr);
    autochart_queue_close(nullptr);
    CHECK(client::runJob("generate", Json::object()).state == AUTOCHART_JOB_FAILED);
}

TEST(levelsAreGeneratedWhateverTheSongIsCalled) {
    startEmpty();
    const client::Ending ending = client::runJob("generate", generation(clickSong(12), "AutoChart " + songName + " Hard"));
    if (ending.state != AUTOCHART_JOB_SUCCEEDED) {
        throw std::runtime_error(ending.result);
    }
    const fs::path level = utf8Path(ending.answer().at("folder").get<std::string>());
    CHECK(level.filename() == utf8Path("AutoChart " + songName + " Hard"));
    CHECK(ending.answer().at("notes").get<int>() > 5);
    const Json info = readJson(level / "Info.dat");
    CHECK(info.at("_songAuthorName") == "Bj\xc3\xb6rk \xe6\x97\xa5\xe6\x9c\xac");
    CHECK(info.at("_songName") == "Se\xc3\xb1or \xd0\x96");
    CHECK(fs::exists(level / "song.egg") && fs::exists(level / "cover.png") && fs::exists(level / "HardStandard.dat"));
    CHECK(!fs::exists(root / "tmp"));
}

TEST(theSameSeedGivesTheSameLevel) {
    startEmpty();
    const fs::path song = clickSong(12);
    const auto first = client::runJob("generate", generation(song, "first"));
    const auto second = client::runJob("generate", generation(song, "second"));
    CHECK(first.state == AUTOCHART_JOB_SUCCEEDED && second.state == AUTOCHART_JOB_SUCCEEDED);
    CHECK(readJson(levels / "first" / "HardStandard.dat") == readJson(levels / "second" / "HardStandard.dat"));
}

TEST(theDensityDecidesHowManyNotesALevelHas) {
    startEmpty();
    const fs::path song = clickSong(12);
    Json sparse = generation(song, "sparse");
    sparse["density"] = 1;
    Json usual = generation(song, "usual");
    usual["density"] = 0;
    const auto sparseEnding = client::runJob("generate", sparse);
    const auto usualEnding = client::runJob("generate", usual);
    CHECK(sparseEnding.answer().at("notes").get<int>() < usualEnding.answer().at("notes").get<int>());
    const Json info = readJson(levels / "sparse" / "Info.dat");
    CHECK(info.at("_difficultyBeatmapSets")[0].at("_difficultyBeatmaps")[0].at("_customData").at("_difficultyLabel") == "1.0/s");
}

// This build uses the same standard library as the headset, so what holds here holds there.
TEST(drawsAreThoseOfTheHeadset) {
    std::mt19937 ownRandom(3);
    std::mt19937 libraryRandom(3);
    std::mt19937 sizes(5);
    for (int draw = 0; draw < 20000; draw++) {
        std::vector<double> weights(1 + sizes() % 30);
        std::ranges::generate(weights, [&] { return std::exp(-static_cast<double>(sizes() % 1000) / 90); });
        std::discrete_distribution<std::size_t> library(weights.begin(), weights.end());
        CHECK(autochart::weightedDraw(weights, ownRandom) == library(libraryRandom));
    }
}

TEST(aCancelledLevelLeavesNothingAmongTheLevels) {
    startEmpty();
    const std::string request = generation(clickSong(240), "cancelled").dump();
    AutoChartJob* job = autochart_job_start("generate", request.c_str(), nullptr);
    std::this_thread::sleep_for(std::chrono::milliseconds(700));
    autochart_job_cancel(job);
    const auto cancelledAt = std::chrono::steady_clock::now();
    const client::Ending ending = client::endingOf(job);
    CHECK(ending.state == AUTOCHART_JOB_CANCELLED);
    CHECK(std::chrono::steady_clock::now() - cancelledAt < std::chrono::seconds(3));
    CHECK(fs::is_empty(levels));
}

TEST(aRunningJobCanBeLetGo) {
    startEmpty();
    const std::string request = generation(clickSong(60), "released").dump();
    AutoChartJob* job = autochart_job_start("generate", request.c_str(), nullptr);
    autochart_job_release(job);
    std::this_thread::sleep_for(std::chrono::seconds(2));
    CHECK(fs::is_empty(levels));
}

TEST(allKindsOfSongsAreRead) {
    for (const char* name : {"tone.mp3", "tone.flac", "tone.wav", "tone.ogg", "tone.m4a"}) {
        const client::Ending ending = client::runJob("preview", {{"song", utf8Text(songs / name)}, {"seconds", 3}});
        if (ending.state != AUTOCHART_JOB_SUCCEEDED) {
            throw std::runtime_error(std::string(name) + ": " + ending.result);
        }
        CHECK(ending.answer().at("sampleRate") == 44100);
        CHECK(std::abs(static_cast<double>(ending.samples.size()) / 2 / 44100 - 3) < 0.1);
        const float loudest = *std::ranges::max_element(ending.samples);
        CHECK(loudest > 0.3f && loudest < 0.7f);
    }
}

TEST(filesThatAreNoSongsAreRefused) {
    const client::Ending ending = client::runJob("preview", {{"song", "README.md"}, {"seconds", 3}});
    CHECK(ending.state == AUTOCHART_JOB_FAILED);
    CHECK(ending.result.starts_with("This file could not be read as audio."));
}

TEST(songsAreFoundAndQueued) {
    startEmpty();
    const fs::path song = clickSong(6);
    const Json found = client::runJob("findSongs", {{"folders", {utf8Text(root), "Z:\\missing"}}}).answer();
    CHECK(found.at("songs") == Json::array({utf8Text(song)}));

    const OpenQueue queue;
    Json content = queue.send({{"command", "setSongs"}, {"songs", found.at("songs")}});
    CHECK(content.at("songs").size() == 1);
    CHECK(content.at("songs")[0].at("title") == "Se\xc3\xb1or \xd0\x96");
    CHECK(content.at("next") == utf8Text(song) && content.at("isNextRequested") == false);

    content = queue.send({{"command", "request"}, {"song", utf8Text(song)}});
    CHECK(content.at("isNextRequested") == true);
    queue.send({{"command", "started"}, {"song", utf8Text(song)}});
    content = queue.send({{"command", "failed"}, {"song", utf8Text(song)}, {"reason", "Too quiet"}});
    CHECK(content.at("songs")[0].at("state") == "Failed" && content.at("songs")[0].at("failure") == "Too quiet");
    CHECK(content.at("next").is_null());
}

TEST(songsOfLevelsCanBeTaken) {
    startEmpty();
    const fs::path level = levels / "123 (Some map)";
    fs::create_directories(level);
    std::ofstream(level / "music.egg") << "song";
    std::ofstream(level / "front.jpg") << "cover";
    std::ofstream(level / "Info.dat") << Json{{"_songName", "What? \xe6\x97\xa5"},
                                              {"_songAuthorName", "Someone"},
                                              {"_songFilename", "music.egg"},
                                              {"_coverImageFilename", "front.jpg"}}
                                             .dump();
    const client::Ending ending = client::runJob("takeSong", {{"levelFolder", utf8Text(level)}, {"songFolder", utf8Text(root / "Songs")}});
    CHECK(ending.state == AUTOCHART_JOB_SUCCEEDED);
    CHECK(fs::exists(root / "Songs" / utf8Path("Someone - What \xe6\x97\xa5.egg")));
    CHECK(fs::exists(root / "Songs" / utf8Path("Someone - What \xe6\x97\xa5.jpg")));

    std::ofstream(level / "Info.dat") << Json{
        {"version", "4.0.1"},
        {"song", {{"title", "New"}, {"author", "Someone"}}},
        {"audio",
         {{"songFilename", "..\\Info.dat"}}}}.dump();
    CHECK(client::runJob("takeSong", {{"levelFolder", utf8Text(level)}, {"songFolder", utf8Text(root / "Songs")}}).result ==
          "This level has no song file.");
}
