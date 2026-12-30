#include "level_generation.hpp"

#include "autochart/chart_seed.hpp"
#include "autochart/density.hpp"
#include "autochart/errors.hpp"
#include "autochart/generation.hpp"
#include "autochart/level_writer.hpp"
#include "autochart/path_text.hpp"
#include "covers.hpp"
#include "level_choices.hpp"
#include "level_publishing.hpp"
#include "song_decoder.hpp"

#include <optional>

namespace autochart::pc {
namespace {

// More threads barely make one difficulty faster, and the game needs its cores.
constexpr int defaultThreadCount = 2;

struct GenerationPlaces {
    std::filesystem::path song;
    std::filesystem::path level;
    std::filesystem::path model;
    // Only the running job may use it.
    std::filesystem::path temporary;
    std::filesystem::path defaultCover;
};

struct SongCover {
    std::filesystem::path file;
    std::vector<Color> pixels;
};

std::filesystem::path pathIn(const Json& request, const char* name) {
    return utf8Path(request.at(name).get<std::string>());
}

GenerationPlaces placesIn(const Json& request) {
    return {.song = pathIn(request, "song"),
            .level = pathIn(request, "levelFolder"),
            .model = pathIn(request, "modelFolder"),
            .temporary = pathIn(request, "temporaryFolder"),
            .defaultCover = pathIn(request, "defaultCover")};
}

SongCover coverFor(const GenerationPlaces& places) {
    const std::filesystem::path cover = places.temporary / "cover.jpg";
    if (!writeCover(places.song, cover)) {
        return {.file = places.defaultCover, .pixels = {}};
    }
    return {.file = cover, .pixels = coverPixels(cover)};
}

unsigned chosenSeed(const Json& request, const GenerationPlaces& places, const LevelSettings& settings) {
    if (request.contains("seed")) {
        return request.at("seed").get<unsigned>();
    }
    return seedLike(places.level.parent_path(), places.song, settings);
}

void removeQuietly(const std::filesystem::path& folder) {
    std::error_code failure;
    std::filesystem::remove_all(folder, failure);
}

}

JobAnswer generateLevelFor(const Json& request, const CancellationToken& cancellation, const ProgressCallback& reportProgress) {
    const GenerationPlaces places = placesIn(request);
    const LevelSettings settings = levelSettings(request);
    std::filesystem::remove_all(places.temporary);
    std::filesystem::create_directories(places.temporary);

    reportProgress("Loading the model", 0);
    const std::unique_ptr<ChartModel> model =
        loadChartModel({.directory = places.model, .quantized = true, .threadCount = request.value("threads", defaultThreadCount)});
    const SongCover cover = coverFor(places);
    const GenerationRequest generation{
        .songPath = places.song,
        .charts = {.difficulties = {settings.difficulty},
                   .extras = settings.extras,
                   .seed = chosenSeed(request, places, settings),
                   .continuation = {},
                   .densities = sameDensity({settings.difficulty}, settings.instantsPerSecond)},
        .levelFolder = places.temporary / "level",
        .coverPath = cover.file,
        .coverPixels = cover.pixels,
        .stage = settings.stage,
    };
    SongDecoder decoder;
    const GenerationResult result = generateLevel(generation, decoder, *model, FixedTempoFitter(), cancellation, reportProgress);
    cancellation.throwIfCancelled();
    const std::filesystem::path level =
        publishLevelAnywhere(generation.levelFolder, places.level.parent_path(), utf8Text(places.level.filename()));
    removeQuietly(places.temporary);
    return {.content = {{"folder", utf8Text(level)},
                        {"notes", result.noteCount},
                        {"stage", stageName(result.stage)},
                        {"seconds", result.timings.totalSeconds},
                        {"modelVersion", model->description().version}},
            .samples = {}};
}

}
