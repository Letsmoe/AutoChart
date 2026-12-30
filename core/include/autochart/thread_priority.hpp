#pragma once

namespace autochart {

// The priority of the thread that creates this. Threads take it over from the one that starts them by themselves on
// Linux and Android, but not on Windows.
class ThreadPriority {
public:
    ThreadPriority();

    // Gives the calling thread the same one.
    void adopt() const;

private:
    int priority = 0;
};

}
