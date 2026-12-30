#pragma once

#include "autochart/cancellation.hpp"
#include "autochart/chart_model.hpp"
#include "autochart/play_recording.hpp"
#include "autochart_pc.h"

#include <nlohmann/json.hpp>

#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

namespace autochart::pc {

using Json = nlohmann::json;

struct JobAnswer {
    Json content = Json::object();
    std::vector<float> samples;
    // Of a play from the site.
    std::shared_ptr<const PlayRecording> recording;
};

using JobWork = std::function<JobAnswer(const CancellationToken&, const ProgressCallback&)>;

enum class JobPriority {
    // Below everything the game does.
    Lowest,
    // For what the player waits for in the menu.
    BelowNormal,
};

// Work on a thread of its own. The thread keeps what it needs alive, so a job can be let go at any time.
class Job {
public:
    Job(JobWork work, JobPriority priority);
    Job(const Job&) = delete;
    ~Job();

    struct Progress {
        AutoChartJobState state = AUTOCHART_JOB_RUNNING;
        double fraction = 0;
        std::string step;
    };

    Progress progress() const;
    void cancel();
    // Empty while the job runs.
    std::string result() const;
    // Copies as many as fit and returns how many there are.
    std::size_t copySamples(float* destination, std::size_t capacity) const;
    // Null unless a finished job brought one.
    std::shared_ptr<const PlayRecording> recording() const;

private:
    struct Shared {
        mutable std::mutex mutex;
        Progress progress;
        std::string result;
        std::vector<float> samples;
        std::shared_ptr<const PlayRecording> recording;
        CancellationToken cancellation;
    };

    static void run(Shared& shared, const JobWork& work);
    static void finish(Shared& shared, AutoChartJobState state, const std::string& result);

    std::shared_ptr<Shared> shared = std::make_shared<Shared>();
};

}
