#include "autochart/generation.hpp"

#include "autochart/beat_tracker.hpp"
#include "autochart/dragons_show.hpp"
#include "autochart/errors.hpp"
#include "autochart/level_writer.hpp"
#include "autochart/parallel.hpp"
#include "autochart/path_text.hpp"
#include "autochart/thread_priority.hpp"
#include "autochart/vorbis_writer.hpp"

#include <chrono>
#include <future>

namespace autochart {
namespace {

// Shorter songs leave nothing to play after the lead-in.
constexpr double minSongSeconds = 5;
constexpr double maxSongSeconds = 20 * 60;

double secondsSince(std::chrono::steady_clock::time_point started) {
    return std::chrono::duration<double>(std::chrono::steady_clock::now() - started).count();
}

LevelInfo levelInfo(const GenerationRequest& request, double durationSeconds, double beatsPerMinute, int framesPerSecond) {
    LevelInfo info{
        .songName = utf8Text(request.songPath.stem()),
        .songSubName = "",
        .songAuthorName = "Unknown",
        .levelAuthorName = "AutoChart",
        .beatsPerMinute = beatsPerMinute,
        .songDurationSeconds = durationSeconds,
        .framesPerSecond = framesPerSecond,
        .coverFileName = "cover" + utf8Text(request.coverPath.extension()),
    };
    const std::size_t separator = info.songName.find(" - ");
    if (separator != std::string::npos) {
        info.songAuthorName = info.songName.substr(0, separator);
        info.songName = info.songName.substr(separator + 3);
    }
    return info;
}

void writeSongFile(const GenerationRequest& request, const StereoAudio& audio, const CancellationToken& cancellation) {
    const std::filesystem::path songFile = request.levelFolder / "song.egg";
    if (isOggVorbisFile(request.songPath)) {
        std::filesystem::copy_file(request.songPath, songFile, std::filesystem::copy_options::overwrite_existing);
        return;
    }
    writeVorbisFile(audio, songFile, cancellation);
}

StereoAudio decodeSong(const GenerationRequest& request, AudioDecoder& decoder, const CancellationToken& cancellation) {
    if (!std::filesystem::is_regular_file(request.songPath)) {
        throw UserError("The song file is no longer there.");
    }
    StereoAudio audio = decoder.decode(request.songPath, cancellation);
    if (audio.durationSeconds() < minSongSeconds) {
        throw UserError("The song is shorter than 5 seconds.");
    }
    if (audio.durationSeconds() > maxSongSeconds) {
        throw UserError("The song is longer than 20 minutes.");
    }
    return audio;
}

struct TimedCharts {
    double beatsPerMinute = 120;
    std::vector<DifficultyChart> charts;
};

// A level has one tempo, so it is fitted to the notes of all its difficulties together.
TimedCharts fitTempo(const ChartRequest& request, const std::vector<ModelChart>& charts, const TempoFitter& fitter) {
    std::vector<Instant> instants;
    for (const ModelChart& chart : charts) {
        instants.insert(instants.end(), chart.instants.begin(), chart.instants.end());
    }
    const TimingFit timing = fitter.fit(instants, charts.front().beatProbabilities, charts.front().framesPerSecond);

    TimedCharts timed{.beatsPerMinute = timing.beatsPerMinute, .charts = {}};
    auto beats = timing.instantBeats.begin();
    for (std::size_t index = 0; index < charts.size(); index++) {
        const std::vector<Instant>& notes = charts[index].instants;
        const std::vector<double> noteBeats(beats, beats + notes.size());
        beats += notes.size();
        if (!notes.empty()) {
            const Difficulty difficulty = request.difficulties[index];
            timed.charts.push_back(DifficultyChart{difficulty, notes, noteBeats, charts[index].extras, request.densityOf(difficulty)});
        }
    }
    return timed;
}

void writeLevel(const GenerationRequest& request, const LevelInfo& info, const std::vector<DifficultyChart>& charts,
                const SongCharts& song) {
    if (!hasGroupLights(info.stage) || !request.charts.extras.lights) {
        writeLevelFiles(request.levelFolder, info, charts, song.lightShow);
        return;
    }
    const std::vector<int> beats = trackBeats(song.charts.front().beatProbabilities, info.framesPerSecond);
    writeLevelFiles(request.levelFolder, info, charts, dragonsShow(song.plan, beats, info.framesPerSecond));
}

std::size_t countNotes(const std::vector<DifficultyChart>& charts) {
    std::size_t count = 0;
    for (const DifficultyChart& chart : charts) {
        for (const Instant& instant : chart.instants) {
            count += instant.left.has_value() + instant.right.has_value();
        }
    }
    return count;
}

}

GenerationResult generateLevel(const GenerationRequest& request, AudioDecoder& decoder, ChartModel& model, const TempoFitter& tempoFitter,
                               const CancellationToken& cancellation, const ProgressCallback& reportProgress) {
    const auto started = std::chrono::steady_clock::now();
    GenerationResult result;

    reportProgress("Reading the song", 0);
    const StereoAudio audio = decodeSong(request, decoder, cancellation);
    result.timings.decodeSeconds = secondsSince(started);
    result.songDurationSeconds = audio.durationSeconds();

    std::filesystem::create_directories(request.levelFolder);
    const ThreadPriority priority;
    std::future<double> songFile = std::async(besideCaller(), [&] {
        priority.adopt();
        const auto encodingStarted = std::chrono::steady_clock::now();
        writeSongFile(request, audio, cancellation);
        return secondsSince(encodingStarted);
    });

    GenerationContext context{.cancellation = cancellation, .reportProgress = reportProgress, .timings = {}};
    const SongCharts song = model.generate(audio, request.charts, context);
    result.timings.model = context.timings;
    const TimedCharts timing = fitTempo(request.charts, song.charts, tempoFitter);
    if (timing.charts.empty()) {
        throw UserError("No notes were found in this song.");
    }

    reportProgress("Saving the level", 0.95);
    const auto writeStarted = std::chrono::steady_clock::now();
    LevelInfo info = levelInfo(request, result.songDurationSeconds, timing.beatsPerMinute, song.charts.front().framesPerSecond);
    info.stage = request.stage.value_or(fittingStage(song.plan.character));
    info.chartSeed = request.charts.seed;
    info.stageColors = colorsOfPicture(request.coverPixels).value_or(StageColors{});
    result.songName = info.songName;
    result.stage = info.stage;

    result.timings.audioEncodeSeconds = songFile.get();
    std::filesystem::copy_file(request.coverPath, request.levelFolder / info.coverFileName,
                               std::filesystem::copy_options::overwrite_existing);
    writeLevel(request, info, timing.charts, song);

    result.noteCount = countNotes(timing.charts);
    result.timings.writeSeconds = secondsSince(writeStarted);
    result.timings.totalSeconds = secondsSince(started);
    return result;
}

}
