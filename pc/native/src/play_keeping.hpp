#pragma once

#include "autochart_play.h"
#include "job.hpp"

#include <span>

namespace autochart::pc {

// Copies the frames and events. Throws UserError and Json::exception for a request that lacks something.
std::unique_ptr<Job> keepPlay(const Json& request, std::span<const AutoChartPlayFrame> frames, std::span<const AutoChartPlayEvent> events,
                              const std::string& modVersion);

}
