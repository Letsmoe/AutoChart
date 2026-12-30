#include "autochart/thread_priority.hpp"

#ifdef _WIN32
#include <windows.h>
#endif

namespace autochart {

#ifdef _WIN32

ThreadPriority::ThreadPriority() : priority(GetThreadPriority(GetCurrentThread())) {}

void ThreadPriority::adopt() const {
    SetThreadPriority(GetCurrentThread(), priority);
}

#else

ThreadPriority::ThreadPriority() = default;

void ThreadPriority::adopt() const {}

#endif

}
