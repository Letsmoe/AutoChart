#pragma once

#include "autochart/cancellation.hpp"
#include "autochart/chart_model.hpp"

#include <functional>
#include <memory>
#include <mutex>
#include <string>

namespace autochart {

struct JobStatus {
    bool isRunning = false;
    std::string text;
    // Of the whole job, 0 to 1.
    double fraction = 0;
};

enum class JobOutcome { Succeeded, Cancelled, Failed };

// Runs one long task at a time on a background thread with lowered priority.
class JobRunner {
public:
    // Returns the text shown when the work is done.
    using Work = std::function<std::string(const CancellationToken&, const ProgressCallback&)>;
    // Called on the main thread with the final text.
    using Finished = std::function<void(JobOutcome, const std::string&)>;

    static JobRunner& instance();

    // Returns false without doing anything while another job runs.
    bool start(Work work, Finished finished);
    void cancel();
    JobStatus status();

    // Called on the main thread after the status changed. Set from the main thread only.
    std::function<void()> onStatusChanged;

private:
    struct Ending {
        JobOutcome outcome;
        std::string text;
    };

    static Ending run(const Work& work, const CancellationToken& cancellation, const ProgressCallback& reportProgress);
    void publish(const JobStatus& next);

    std::mutex mutex;
    JobStatus current;
    std::shared_ptr<CancellationToken> cancellation;
};

}
