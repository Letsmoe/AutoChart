#include "decoded_songs.hpp"

#include "main.hpp"
#include "media_decoder.hpp"

#include <sys/resource.h>
#include <unistd.h>

#include <chrono>
#include <exception>
#include <future>
#include <optional>
#include <thread>
#include <utility>

namespace autochart {
namespace {

// Decoded audio takes about 20 MB a minute, and a running import holds a song of its own.
constexpr double maxPreparedSeconds = 8 * 60;
constexpr std::chrono::milliseconds cancellationCheckInterval{20};
// As for other background jobs.
constexpr int backgroundNiceness = 5;

// Empty if the song is too long to be kept, or its length is unknown.
std::optional<StereoAudio> decodeAhead(const std::filesystem::path& song, const CancellationToken& cancellation) {
    const std::optional<double> seconds = MediaDecoder::songSeconds(song);
    if (!seconds || *seconds > maxPreparedSeconds) {
        return std::nullopt;
    }
    return MediaDecoder().decode(song, cancellation);
}

}

struct DecodedSongs::Decoding {
    std::filesystem::path song;
    CancellationToken cancellation;
    std::promise<std::optional<StereoAudio>> audio;
};

DecodedSongs& DecodedSongs::instance() {
    static DecodedSongs songs;
    return songs;
}

void DecodedSongs::prepare(const std::filesystem::path& song) {
    const std::lock_guard lock(mutex);
    if (current && current->song == song) {
        return;
    }
    if (current) {
        current->cancellation.cancel();
    }
    current = std::make_shared<Decoding>();
    current->song = song;
    std::thread([decoding = current] {
        setpriority(PRIO_PROCESS, gettid(), backgroundNiceness);
        try {
            decoding->audio.set_value(decodeAhead(decoding->song, decoding->cancellation));
        } catch (...) {
            decoding->audio.set_exception(std::current_exception());
        }
    }).detach();
}

void DecodedSongs::drop() {
    const std::lock_guard lock(mutex);
    if (current) {
        current->cancellation.cancel();
    }
    current.reset();
}

StereoAudio DecodedSongs::take(const std::filesystem::path& song, const CancellationToken& cancellation) {
    const std::shared_ptr<Decoding> decoding = release(song);
    if (!decoding) {
        return MediaDecoder().decode(song, cancellation);
    }
    std::future<std::optional<StereoAudio>> audio = decoding->audio.get_future();
    while (audio.wait_for(cancellationCheckInterval) != std::future_status::ready) {
        if (cancellation.isCancelled()) {
            decoding->cancellation.cancel();
            throw GenerationCancelled();
        }
    }
    std::optional<StereoAudio> decoded = audio.get();
    if (!decoded) {
        return MediaDecoder().decode(song, cancellation);
    }
    logger.info("Used the song decoded ahead of time");
    return std::move(*decoded);
}

std::shared_ptr<DecodedSongs::Decoding> DecodedSongs::release(const std::filesystem::path& song) {
    const std::lock_guard lock(mutex);
    if (!current || current->song != song) {
        return nullptr;
    }
    return std::exchange(current, nullptr);
}

}
