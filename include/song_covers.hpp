#pragma once

#include "job_runner.hpp"

#include <filesystem>
#include <functional>
#include <set>
#include <vector>

namespace autochart {

// The covers of all songs, whether or not they have a level yet. Main thread only.
class SongCovers {
public:
    static SongCovers& instance();

    // Prepares the covers of songs that were not looked at yet, a few at a time in the background.
    void prepare(const std::vector<std::filesystem::path>& songs);
    // The mod's own cover for songs that have none, or whose cover is not prepared yet.
    std::filesystem::path of(const std::filesystem::path& song) const;

    // Called when more covers are there.
    std::function<void()> onChanged;

private:
    SongCovers() = default;

    void prepareNext();

    JobRunner loader;
    std::vector<std::filesystem::path> waiting;
    std::set<std::filesystem::path> withCover;
    std::set<std::filesystem::path> withoutCover;
};

}
