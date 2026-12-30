#pragma once

#include "autochart_pc.h"
#include "job.hpp"

#include <memory>

struct AutoChartJob {
    std::unique_ptr<autochart::pc::Job> job;
};
