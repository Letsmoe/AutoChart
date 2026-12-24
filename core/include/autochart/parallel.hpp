#pragma once

#include <cstddef>
#include <functional>

namespace autochart {

// Runs task(0) to task(taskCount - 1) on up to workerCount threads and waits for them. After a failure
// no further task starts, and the first exception is rethrown.
void runInParallel(std::size_t taskCount, int workerCount, const std::function<void(std::size_t)>& task);

}
