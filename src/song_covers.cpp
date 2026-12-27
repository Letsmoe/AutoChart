#include "song_covers.hpp"

#include "autochart/song_library.hpp"
#include "cover_art.hpp"
#include "paths.hpp"

#include <algorithm>
#include <iterator>
#include <memory>

namespace autochart {
namespace {

// The song list is rebuilt after each batch.
constexpr std::size_t songsPerBatch = 12;

using Songs = std::vector<std::filesystem::path>;

std::filesystem::path coverFile(const std::filesystem::path& song) {
    return paths::coverDirectory / (song.filename().string() + ".jpg");
}

bool isOlder(const std::filesystem::path& file, const std::filesystem::path& other) {
    std::error_code failure;
    const auto fileTime = std::filesystem::last_write_time(file, failure);
    return failure || fileTime < std::filesystem::last_write_time(other, failure);
}

bool isUpToDate(const std::filesystem::path& cover, const std::filesystem::path& song) {
    const std::filesystem::path source = findSidecarCover(song).value_or(song);
    return std::filesystem::exists(cover) && !isOlder(cover, source);
}

Songs songsWithCover(const Songs& songs, const CancellationToken& cancellation) {
    std::filesystem::create_directories(paths::coverDirectory);
    Songs found;
    for (const std::filesystem::path& song : songs) {
        cancellation.throwIfCancelled();
        const std::filesystem::path cover = coverFile(song);
        if (isUpToDate(cover, song) || writeCover(song, cover)) {
            found.push_back(song);
        }
    }
    return found;
}

}

SongCovers& SongCovers::instance() {
    static SongCovers covers;
    return covers;
}

void SongCovers::prepare(const Songs& songs) {
    waiting.clear();
    std::copy_if(songs.begin(), songs.end(), std::back_inserter(waiting),
                 [this](const std::filesystem::path& song) { return !withCover.contains(song) && !withoutCover.contains(song); });
    prepareNext();
}

std::filesystem::path SongCovers::of(const std::filesystem::path& song) const {
    if (withCover.contains(song)) {
        return coverFile(song);
    }
    return paths::defaultCover;
}

// Does nothing while a batch is prepared; its end calls this again.
void SongCovers::prepareNext() {
    if (waiting.empty() || loader.status().isRunning) {
        return;
    }
    const auto batchEnd = waiting.begin() + static_cast<std::ptrdiff_t>(std::min(songsPerBatch, waiting.size()));
    const Songs batch(waiting.begin(), batchEnd);
    waiting.erase(waiting.begin(), batchEnd);

    const auto found = std::make_shared<Songs>();
    loader.start(
        [batch, found](const CancellationToken& cancellation, const ProgressCallback&) {
            *found = songsWithCover(batch, cancellation);
            return std::string();
        },
        [this, batch, found](JobOutcome, const std::string&) {
            withoutCover.insert(batch.begin(), batch.end());
            withCover.insert(found->begin(), found->end());
            if (onChanged) {
                onChanged();
            }
            prepareNext();
        });
}

}
