#pragma once

#include "job.hpp"

#include <memory>
#include <string>

namespace autochart::pc {

// Throws UserError for an unknown kind and Json::exception for a request that lacks something.
std::unique_ptr<Job> startJob(const std::string& kind, const Json& request);

}
