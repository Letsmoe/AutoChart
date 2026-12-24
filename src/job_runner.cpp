#include "job_runner.hpp"

#include "autochart/errors.hpp"
#include "main.hpp"

#include "bsml/shared/BSML/MainThreadScheduler.hpp"

#include <sys/resource.h>
#include <unistd.h>

#include <new>
#include <thread>

namespace autochart {
namespace {

// Below the game's render and audio threads; the threads the model runtime starts inherit it.
constexpr int backgroundNiceness = 5;

}

JobRunner& JobRunner::instance() {
    static JobRunner runner;
    return runner;
}

bool JobRunner::start(Work work, Finished finished) {
    std::shared_ptr<CancellationToken> token;
    {
        const std::lock_guard lock(mutex);
        if (current.isRunning) {
            return false;
        }
        current.isRunning = true;
        cancellation = std::make_shared<CancellationToken>();
        token = cancellation;
    }
    publish({true, "Starting"});
    std::thread([this, work = std::move(work), finished = std::move(finished), token] {
        setpriority(PRIO_PROCESS, gettid(), backgroundNiceness);
        const Ending ending = run(work, *token, [this](const std::string& stage, double fraction) { publish({true, stage, fraction}); });
        publish({false, ending.text});
        BSML::MainThreadScheduler::Schedule([finished, ending] { finished(ending.outcome, ending.text); });
    }).detach();
    return true;
}

void JobRunner::cancel() {
    const std::lock_guard lock(mutex);
    if (current.isRunning && cancellation) {
        logger.info("Cancelling the running job");
        cancellation->cancel();
    }
}

JobStatus JobRunner::status() {
    const std::lock_guard lock(mutex);
    return current;
}

JobRunner::Ending JobRunner::run(const Work& work, const CancellationToken& token, const ProgressCallback& reportProgress) {
    try {
        return {JobOutcome::Succeeded, work(token, reportProgress)};
    } catch (const GenerationCancelled&) {
        logger.info("Job cancelled");
        return {JobOutcome::Cancelled, "Cancelled."};
    } catch (const UserError& failure) {
        logger.error("Job failed: {}", failure.what());
        return {JobOutcome::Failed, failure.what()};
    } catch (const std::bad_alloc&) {
        logger.error("Job ran out of memory");
        return {JobOutcome::Failed, "The headset ran out of memory. Try a shorter song."};
    } catch (const std::exception& failure) {
        logger.error("Job failed unexpectedly: {}", failure.what());
        return {JobOutcome::Failed, std::string("Something went wrong: ") + failure.what()};
    }
}

void JobRunner::publish(const JobStatus& next) {
    {
        const std::lock_guard lock(mutex);
        current = next;
    }
    BSML::MainThreadScheduler::Schedule([this] {
        if (onStatusChanged) {
            onStatusChanged();
        }
    });
}

}
