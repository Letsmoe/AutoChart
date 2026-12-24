#pragma once

#include <atomic>
#include <stdexcept>

namespace autochart {

class GenerationCancelled : public std::runtime_error {
public:
    GenerationCancelled() : std::runtime_error("Generation was cancelled.") {}
};

class CancellationToken {
public:
    void cancel() {
        cancelled = true;
    }

    bool isCancelled() const {
        return cancelled;
    }

    void throwIfCancelled() const {
        if (cancelled) {
            throw GenerationCancelled();
        }
    }

private:
    std::atomic<bool> cancelled{false};
};

}
