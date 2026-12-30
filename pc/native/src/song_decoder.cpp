#include "song_decoder.hpp"

#include "autochart/errors.hpp"
#include "autochart/path_text.hpp"
#include "autochart/vorbis_reader.hpp"
#include "autochart/vorbis_writer.hpp"
#include "windows_decoder.hpp"

#include <dr_flac.h>
#include <dr_mp3.h>
#include <dr_wav.h>

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <set>
#include <string>
#include <vector>

namespace autochart::pc {
namespace {

constexpr std::size_t framesPerRead = 16384;

// One reader per library, all with the same functions.
struct FlacReader {
    explicit FlacReader(const std::filesystem::path& path) : flac(drflac_open_file_w(path.c_str(), nullptr)) {}
    FlacReader(const FlacReader&) = delete;
    ~FlacReader() {
        drflac_close(flac);
    }

    bool isOpen() const {
        return flac != nullptr;
    }
    int sampleRate() const {
        return static_cast<int>(flac->sampleRate);
    }
    int channelCount() const {
        return flac->channels;
    }
    std::uint64_t read(float* samples) {
        return drflac_read_pcm_frames_f32(flac, framesPerRead, samples);
    }

    drflac* flac;
};

struct WavReader {
    explicit WavReader(const std::filesystem::path& path) : opened(drwav_init_file_w(&wav, path.c_str(), nullptr) != 0) {}
    WavReader(const WavReader&) = delete;
    ~WavReader() {
        if (opened) {
            drwav_uninit(&wav);
        }
    }

    bool isOpen() const {
        return opened;
    }
    int sampleRate() const {
        return static_cast<int>(wav.sampleRate);
    }
    int channelCount() const {
        return wav.channels;
    }
    std::uint64_t read(float* samples) {
        return drwav_read_pcm_frames_f32(&wav, framesPerRead, samples);
    }

    drwav wav{};
    bool opened;
};

struct Mp3Reader {
    explicit Mp3Reader(const std::filesystem::path& path) : opened(drmp3_init_file_w(&mp3, path.c_str(), nullptr) != 0) {}
    Mp3Reader(const Mp3Reader&) = delete;
    ~Mp3Reader() {
        if (opened) {
            drmp3_uninit(&mp3);
        }
    }

    bool isOpen() const {
        return opened;
    }
    int sampleRate() const {
        return static_cast<int>(mp3.sampleRate);
    }
    int channelCount() const {
        return static_cast<int>(mp3.channels);
    }
    std::uint64_t read(float* samples) {
        return drmp3_read_pcm_frames_f32(&mp3, framesPerRead, samples);
    }

    drmp3 mp3{};
    bool opened;
};

// Without samples if the file is of another kind.
template <typename Reader>
StereoAudio readWith(const std::filesystem::path& path, const CancellationToken& cancellation) {
    Reader reader(path);
    if (!reader.isOpen() || reader.channelCount() == 0) {
        return {};
    }
    StereoAudio audio{.sampleRate = reader.sampleRate(), .channelCount = std::min(reader.channelCount(), 2), .left = {}, .right = {}};
    std::vector<float> samples(framesPerRead * static_cast<std::size_t>(reader.channelCount()));
    std::uint64_t frameCount = reader.read(samples.data());
    while (frameCount > 0) {
        cancellation.throwIfCancelled();
        const std::size_t sampleCount = static_cast<std::size_t>(frameCount) * static_cast<std::size_t>(reader.channelCount());
        appendInterleaved(audio, std::span(samples).first(sampleCount), reader.channelCount());
        frameCount = reader.read(samples.data());
    }
    return audio;
}

// The MP3 reader looks for anything like an MP3 frame, which other compressed files hold by chance.
bool isLeftToWindows(const std::filesystem::path& path) {
    static const std::set<std::string> extensions{".m4a", ".mp4", ".aac", ".opus", ".wma"};
    std::string extension = utf8Text(path.extension());
    std::ranges::transform(extension, extension.begin(), [](unsigned char letter) { return std::tolower(letter); });
    return extensions.contains(extension);
}

StereoAudio decodeFile(const std::filesystem::path& path, const CancellationToken& cancellation) {
    if (isOggVorbisFile(path)) {
        return readVorbisFile(path, cancellation);
    }
    if (isLeftToWindows(path)) {
        return decodeWithWindows(path, cancellation);
    }
    using Read = StereoAudio (*)(const std::filesystem::path&, const CancellationToken&);
    for (const Read read : {readWith<FlacReader>, readWith<WavReader>, readWith<Mp3Reader>}) {
        StereoAudio audio = read(path, cancellation);
        if (!audio.left.empty()) {
            return audio;
        }
    }
    return decodeWithWindows(path, cancellation);
}

}

StereoAudio SongDecoder::decode(const std::filesystem::path& songPath, const CancellationToken& cancellation) {
    StereoAudio audio = decodeFile(songPath, cancellation);
    if (audio.sampleRate <= 0 || audio.left.empty()) {
        throw UserError("This file could not be read as audio.");
    }
    return audio;
}

StereoAudio decodePreview(const std::filesystem::path& songPath, double seconds, const CancellationToken& cancellation) {
    if (isOggVorbisFile(songPath)) {
        return readVorbisPreview(songPath, seconds, cancellation);
    }
    StereoAudio audio = SongDecoder().decode(songPath, cancellation);
    const auto first = static_cast<std::size_t>(previewStart(audio.durationSeconds(), seconds) * audio.sampleRate);
    const std::size_t start = std::min(first, audio.left.size());
    const std::size_t end = std::min(audio.left.size(), start + static_cast<std::size_t>(seconds * audio.sampleRate));
    audio.left = {audio.left.begin() + static_cast<std::ptrdiff_t>(start), audio.left.begin() + static_cast<std::ptrdiff_t>(end)};
    audio.right = {audio.right.begin() + static_cast<std::ptrdiff_t>(start), audio.right.begin() + static_cast<std::ptrdiff_t>(end)};
    return audio;
}

}
