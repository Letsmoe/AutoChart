#include "autochart/parallel.hpp"

#include "autochart/thread_priority.hpp"

#include <algorithm>
#include <atomic>
#include <exception>
#include <mutex>
#include <thread>
#include <vector>

namespace autochart {
namespace {

struct SharedWork {
    std::size_t taskCount;
    const std::function<void(std::size_t)>& task;
    std::atomic<std::size_t> nextTask{0};
    std::mutex mutex;
    std::exception_ptr failure;

    void recordFailure() {
        const std::lock_guard lock(mutex);
        if (!failure) {
            failure = std::current_exception();
        }
        nextTask = taskCount;
    }

    void work() {
        try {
            for (std::size_t index = nextTask++; index < taskCount; index = nextTask++) {
                task(index);
            }
        } catch (...) {
            recordFailure();
        }
    }
};

}

std::launch besideCaller() {
    return std::launch::async;
}

void runInParallel(std::size_t taskCount, int workerCount, const std::function<void(std::size_t)>& task) {
    SharedWork shared{.taskCount = taskCount, .task = task};
    const ThreadPriority priority;
    std::vector<std::thread> helpers;
    const std::size_t threadCount = std::min(taskCount, static_cast<std::size_t>(std::max(1, workerCount)));
    for (std::size_t helper = 1; helper < threadCount; helper++) {
        helpers.emplace_back([&shared, &priority] {
            priority.adopt();
            shared.work();
        });
    }
    shared.work();
    for (std::thread& helper : helpers) {
        helper.join();
    }
    if (shared.failure) {
        std::rethrow_exception(shared.failure);
    }
}

}
