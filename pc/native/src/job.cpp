#include "job.hpp"

#include "autochart/errors.hpp"

#include <windows.h>

#include <algorithm>
#include <exception>
#include <new>
#include <thread>

namespace autochart::pc {
namespace {

int threadPriority(JobPriority priority) {
    if (priority == JobPriority::Lowest) {
        return THREAD_PRIORITY_LOWEST;
    }
    return THREAD_PRIORITY_BELOW_NORMAL;
}

}

Job::Job(JobWork work, JobPriority priority) {
    std::thread([shared = shared, work = std::move(work), priority] {
        SetThreadPriority(GetCurrentThread(), threadPriority(priority));
        run(*shared, work);
    }).detach();
}

Job::~Job() {
    cancel();
}

Job::Progress Job::progress() const {
    const std::lock_guard lock(shared->mutex);
    return shared->progress;
}

void Job::cancel() {
    shared->cancellation.cancel();
}

std::string Job::result() const {
    const std::lock_guard lock(shared->mutex);
    return shared->result;
}

std::size_t Job::copySamples(float* destination, std::size_t capacity) const {
    const std::lock_guard lock(shared->mutex);
    if (destination != nullptr) {
        std::copy_n(shared->samples.begin(), std::min(capacity, shared->samples.size()), destination);
    }
    return shared->samples.size();
}

std::shared_ptr<const PlayRecording> Job::recording() const {
    const std::lock_guard lock(shared->mutex);
    return shared->recording;
}

void Job::run(Shared& shared, const JobWork& work) {
    const ProgressCallback report = [&shared](const std::string& step, double fraction) {
        const std::lock_guard lock(shared.mutex);
        shared.progress.step = step;
        shared.progress.fraction = fraction;
    };
    try {
        JobAnswer answer = work(shared.cancellation, report);
        const std::string content = answer.content.dump(-1, ' ', false, Json::error_handler_t::replace);
        {
            const std::lock_guard lock(shared.mutex);
            shared.samples = std::move(answer.samples);
            shared.recording = std::move(answer.recording);
        }
        finish(shared, AUTOCHART_JOB_SUCCEEDED, content);
    } catch (const GenerationCancelled&) {
        finish(shared, AUTOCHART_JOB_CANCELLED, "Cancelled.");
    } catch (const UserError& failure) {
        finish(shared, AUTOCHART_JOB_FAILED, failure.what());
    } catch (const std::bad_alloc&) {
        finish(shared, AUTOCHART_JOB_FAILED, "There is not enough memory. Try a shorter song.");
    } catch (const std::exception& failure) {
        finish(shared, AUTOCHART_JOB_FAILED, std::string("Something went wrong: ") + failure.what());
    } catch (...) {
        finish(shared, AUTOCHART_JOB_FAILED, "Something went wrong.");
    }
}

void Job::finish(Shared& shared, AutoChartJobState state, const std::string& result) {
    const std::lock_guard lock(shared.mutex);
    shared.result = result;
    shared.progress.state = state;
    if (state == AUTOCHART_JOB_SUCCEEDED) {
        shared.progress.fraction = 1;
    }
}

}
