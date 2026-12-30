#include "autochart_run.h"

#include "answers.hpp"
#include "autochart/errors.hpp"
#include "autochart/level_run.hpp"
#include "c_helpers.hpp"
#include "playlist_downloads.hpp"

using autochart::LevelEnd;
using autochart::LevelRun;
using autochart::RunState;
using autochart::UserError;
using autochart::pc::givenText;
using autochart::pc::guarded;
using autochart::pc::Json;
using autochart::pc::jsonText;
using autochart::pc::required;

struct AutoChartRun {
    LevelRun run;
};

struct AutoChartDownloads {
    autochart::pc::PlaylistDownloads downloads;
};

namespace {

static_assert(static_cast<int>(RunState::Idle) == AUTOCHART_RUN_IDLE && static_cast<int>(RunState::Countdown) == AUTOCHART_RUN_COUNTDOWN &&
              static_cast<int>(RunState::Paused) == AUTOCHART_RUN_PAUSED &&
              static_cast<int>(RunState::Preparing) == AUTOCHART_RUN_PREPARING &&
              static_cast<int>(RunState::Playing) == AUTOCHART_RUN_PLAYING &&
              static_cast<int>(RunState::Finished) == AUTOCHART_RUN_FINISHED);

void start(LevelRun& run, const Json& command) {
    std::vector<autochart::RunEntry> entries;
    for (const Json& title : command.at("titles")) {
        entries.push_back({.title = title.get<std::string>()});
    }
    run.start(std::move(entries));
}

LevelEnd endNamed(const std::string& name) {
    if (name == "Cleared") {
        return LevelEnd::Cleared;
    }
    if (name == "Failed") {
        return LevelEnd::Failed;
    }
    if (name == "Quit") {
        return LevelEnd::Quit;
    }
    throw UserError("A level cannot end with " + name + ".");
}

void finishLevel(LevelRun& run, const Json& command) {
    run.levelEnded({.end = endNamed(command.at("end").get<std::string>()),
                    .seconds = command.at("seconds").get<double>(),
                    .notesHit = command.at("notesHit").get<int>(),
                    .longestCombo = command.at("longestCombo").get<int>()});
}

void obey(LevelRun& run, const Json& command) {
    const std::string name = command.at("command").get<std::string>();
    if (name == "start") {
        start(run, command);
    } else if (name == "started") {
        run.levelStarted();
    } else if (name == "ended") {
        finishLevel(run, command);
    } else if (name == "unavailable") {
        run.levelUnavailable(command.at("reason").get<std::string>());
    } else if (name == "lost") {
        run.levelLost();
    } else if (name == "skip") {
        run.skip();
    } else if (name == "pause") {
        run.pause();
    } else if (name == "resume") {
        run.resume();
    } else if (name == "stop") {
        run.stop();
    } else if (name == "close") {
        run.close();
    } else if (name != "show") {
        throw UserError("A run does not know the command " + name + ".");
    }
}

Json contentOf(const LevelRun& run) {
    return {{"notice", run.notice()}, {"summary", summaryText(run.summary())}, {"bestMoment", bestMomentText(run.summary())}};
}

}

char* autochart_ask(const char* kind, const char* request, char** error) {
    return guarded<char*>(error, nullptr,
                          [&] { return givenText(jsonText(autochart::pc::answerTo(required(kind), Json::parse(required(request))))); });
}

AutoChartRun* autochart_run_open(void) {
    return guarded<AutoChartRun*>(nullptr, nullptr, [] { return new AutoChartRun; });
}

void autochart_run_tick(AutoChartRun* run, double elapsedSeconds, AutoChartRunStanding* standing) {
    if (run == nullptr || standing == nullptr) {
        return;
    }
    run->run.tick(elapsedSeconds);
    *standing = {.preparingSeconds = run->run.preparingSeconds(),
                 .state = static_cast<int32_t>(run->run.state()),
                 .position = static_cast<int32_t>(run->run.position()),
                 .secondsLeft = run->run.secondsLeft(),
                 .attempt = run->run.attempt()};
}

char* autochart_run_send(AutoChartRun* run, const char* command, char** error) {
    return guarded<char*>(error, nullptr, [&] {
        if (run == nullptr) {
            throw UserError("The run is not open.");
        }
        obey(run->run, Json::parse(required(command)));
        return givenText(jsonText(contentOf(run->run)));
    });
}

void autochart_run_close(AutoChartRun* run) {
    delete run;
}

AutoChartDownloads* autochart_downloads_open(const char* request, char** error) {
    return guarded<AutoChartDownloads*>(
        error, nullptr, [&] { return new AutoChartDownloads{autochart::pc::PlaylistDownloads(Json::parse(required(request)))}; });
}

char* autochart_downloads_send(AutoChartDownloads* downloads, const char* command, char** error) {
    return guarded<char*>(error, nullptr, [&] {
        if (downloads == nullptr) {
            throw UserError("The downloads are not open.");
        }
        return givenText(jsonText(downloads->downloads.apply(Json::parse(required(command)))));
    });
}

void autochart_downloads_close(AutoChartDownloads* downloads) {
    delete downloads;
}
