#pragma once

#include "autochart/audio.hpp"

#include <filesystem>
#include <memory>
#include <mutex>

namespace autochart {

// Decodes the song the player looks at ahead of time, because decoding takes about a third of making a level.
class DecodedSongs {
public:
    static DecodedSongs& instance();

    // Starts to decode the song in the background, in place of the one before.
    void prepare(const std::filesystem::path& song);
    // Frees the memory of a song that was not taken.
    void drop();
    // Waits for the song if it was prepared, else decodes it.
    StereoAudio take(const std::filesystem::path& song, const CancellationToken& cancellation);

private:
    struct Decoding;

    DecodedSongs() = default;

    // Null if the song was not prepared.
    std::shared_ptr<Decoding> release(const std::filesystem::path& song);

    std::mutex mutex;
    std::shared_ptr<Decoding> current;
};

// Hands out the song that was prepared.
class PreparedDecoder : public AudioDecoder {
public:
    StereoAudio decode(const std::filesystem::path& songPath, const CancellationToken& cancellation) override {
        return DecodedSongs::instance().take(songPath, cancellation);
    }
};

}
