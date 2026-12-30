#pragma once

#include "autochart_pc.h"

#include <nlohmann/json.hpp>

#include <chrono>
#include <string>
#include <thread>
#include <vector>

// Uses the library as any other program would, through its C interface only.
namespace client {

using Json = nlohmann::json;

inline std::string takenText(char* text) {
    if (text == nullptr) {
        return "";
    }
    const std::string copy = text;
    autochart_text_free(text);
    return copy;
}

struct Ending {
    int state = AUTOCHART_JOB_RUNNING;
    std::string result;
    std::vector<float> samples;

    Json answer() const {
        return Json::parse(result);
    }
};

inline Ending endingOf(AutoChartJob* job) {
    while (autochart_job_poll(job, nullptr, nullptr) == AUTOCHART_JOB_RUNNING) {
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    Ending ending{.state = autochart_job_poll(job, nullptr, nullptr), .result = takenText(autochart_job_result(job)), .samples = {}};
    ending.samples.resize(static_cast<std::size_t>(autochart_job_samples(job, nullptr, 0)));
    autochart_job_samples(job, ending.samples.data(), static_cast<int64_t>(ending.samples.size()));
    autochart_job_release(job);
    return ending;
}

inline Ending runJob(const std::string& kind, const Json& request) {
    char* error = nullptr;
    AutoChartJob* job = autochart_job_start(kind.c_str(), request.dump().c_str(), &error);
    if (job == nullptr) {
        return {.state = AUTOCHART_JOB_FAILED, .result = takenText(error), .samples = {}};
    }
    return endingOf(job);
}

}
