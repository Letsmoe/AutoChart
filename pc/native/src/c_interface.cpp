#include "autochart_pc.h"

#include "autochart/community_levels.hpp"
#include "autochart/density.hpp"
#include "autochart/errors.hpp"
#include "autochart/extras.hpp"
#include "autochart/stage.hpp"
#include "c_helpers.hpp"
#include "c_job.hpp"
#include "play_keeping.hpp"
#include "song_queue.hpp"
#include "work.hpp"

#include <cstdlib>
#include <memory>
#include <sstream>
#include <string>

using autochart::pc::givenText;
using autochart::pc::guarded;
using autochart::pc::Json;
using autochart::pc::jsonText;
using autochart::pc::required;

struct AutoChartQueue {
    autochart::pc::SongQueue queue;
};

namespace {

Json description() {
    Json difficulties = Json::array();
    Json densities = Json::array();
    for (autochart::Difficulty difficulty : autochart::allDifficulties) {
        difficulties.push_back(autochart::difficultyName(difficulty));
        densities.push_back(autochart::usualDensity(difficulty));
    }
    Json stages = Json::array();
    for (autochart::Stage stage : autochart::allStages) {
        stages.push_back(autochart::stageName(stage));
    }
    Json extras = Json::array();
    const autochart::ExtraSwitches allOff{.arcs = false, .chains = false, .bombs = false, .walls = false, .lights = false};
    std::istringstream extraNames(autochart::switchedOff(allOff));
    for (std::string name; extraNames >> name;) {
        extras.push_back(name);
    }
    return Json{{"version", VERSION},
                {"difficulties", difficulties},
                {"densities", densities},
                {"stages", stages},
                {"extras", extras},
                {"site", autochart::siteName()},
                {"siteFolderPrefix", autochart::siteFolderPrefix}};
}

}

int32_t autochart_interface_version(void) {
    return AUTOCHART_INTERFACE_VERSION;
}

char* autochart_describe(void) {
    return guarded<char*>(nullptr, nullptr, [] { return givenText(jsonText(description())); });
}

void autochart_text_free(char* text) {
    std::free(text);
}

AutoChartJob* autochart_job_start(const char* kind, const char* request, char** error) {
    return guarded<AutoChartJob*>(
        error, nullptr, [&] { return new AutoChartJob{autochart::pc::startJob(required(kind), Json::parse(required(request)))}; });
}

// Tells the site that the play is from the PC.
AutoChartJob* autochart_play_keep(const char* request, const AutoChartPlayFrame* frames, int64_t frameCount,
                                  const AutoChartPlayEvent* events, int64_t eventCount, char** error) {
    return guarded<AutoChartJob*>(error, nullptr, [&] {
        if (frameCount < 0 || eventCount < 0) {
            throw autochart::UserError("The play is damaged.");
        }
        return new AutoChartJob{autochart::pc::keepPlay(Json::parse(required(request)),
                                                        std::span(frames, static_cast<std::size_t>(frameCount)),
                                                        std::span(events, static_cast<std::size_t>(eventCount)), VERSION " for PC")};
    });
}

int32_t autochart_job_poll(AutoChartJob* job, double* fraction, char** step) {
    if (job == nullptr) {
        return AUTOCHART_JOB_FAILED;
    }
    return guarded<int32_t>(nullptr, AUTOCHART_JOB_FAILED, [&] {
        const autochart::pc::Job::Progress progress = job->job->progress();
        if (fraction != nullptr) {
            *fraction = progress.fraction;
        }
        if (step != nullptr) {
            *step = givenText(progress.step);
        }
        return static_cast<int32_t>(progress.state);
    });
}

void autochart_job_cancel(AutoChartJob* job) {
    if (job != nullptr) {
        job->job->cancel();
    }
}

char* autochart_job_result(AutoChartJob* job) {
    if (job == nullptr) {
        return nullptr;
    }
    return guarded<char*>(nullptr, nullptr, [&]() -> char* {
        if (job->job->progress().state == AUTOCHART_JOB_RUNNING) {
            return nullptr;
        }
        return givenText(job->job->result());
    });
}

int64_t autochart_job_samples(AutoChartJob* job, float* destination, int64_t capacity) {
    if (job == nullptr || capacity < 0) {
        return 0;
    }
    return guarded<int64_t>(nullptr, 0,
                            [&] { return static_cast<int64_t>(job->job->copySamples(destination, static_cast<std::size_t>(capacity))); });
}

void autochart_job_release(AutoChartJob* job) {
    delete job;
}

AutoChartQueue* autochart_queue_open(const char* request, char** error) {
    return guarded<AutoChartQueue*>(error, nullptr,
                                    [&] { return new AutoChartQueue{autochart::pc::SongQueue(Json::parse(required(request)))}; });
}

char* autochart_queue_send(AutoChartQueue* queue, const char* command, char** error) {
    return guarded<char*>(error, nullptr, [&] {
        if (queue == nullptr) {
            throw autochart::UserError("The queue is not open.");
        }
        queue->queue.apply(Json::parse(required(command)));
        return givenText(jsonText(queue->queue.content()));
    });
}

void autochart_queue_close(AutoChartQueue* queue) {
    delete queue;
}
