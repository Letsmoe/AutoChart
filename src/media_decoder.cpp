#include "media_decoder.hpp"

#include "autochart/errors.hpp"
#include "autochart/vorbis_reader.hpp"
#include "autochart/vorbis_writer.hpp"
#include "main.hpp"

#include <media/NdkMediaCodec.h>
#include <media/NdkMediaExtractor.h>
#include <media/NdkMediaFormat.h>

#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#include <limits>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace autochart {
namespace {

constexpr int64_t bufferTimeoutMicroseconds = 10'000;
// About ten seconds without any progress.
constexpr int maxIdleRounds = 1000;
constexpr int maxSongSeconds = 20 * 60;

struct FileDescriptor {
    explicit FileDescriptor(const std::filesystem::path& path) : descriptor(open(path.c_str(), O_RDONLY | O_CLOEXEC)) {}

    FileDescriptor(const FileDescriptor&) = delete;

    ~FileDescriptor() {
        if (descriptor >= 0) {
            close(descriptor);
        }
    }

    int descriptor;
};

using Extractor = std::unique_ptr<AMediaExtractor, decltype(&AMediaExtractor_delete)>;
using Codec = std::unique_ptr<AMediaCodec, decltype(&AMediaCodec_delete)>;
using Format = std::unique_ptr<AMediaFormat, decltype(&AMediaFormat_delete)>;

struct PcmLayout {
    int sampleRate = 0;
    int channelCount = 0;
    PcmEncoding encoding = PcmEncoding::Int16;
};

UserError unreadable(const std::string& detail) {
    logger.error("Decoding failed: {}", detail);
    return UserError("This file could not be read as audio. (" + detail + ")");
}

void readLayout(AMediaFormat* format, PcmLayout& layout) {
    int32_t value = 0;
    if (AMediaFormat_getInt32(format, AMEDIAFORMAT_KEY_SAMPLE_RATE, &value)) {
        layout.sampleRate = value;
    }
    if (AMediaFormat_getInt32(format, AMEDIAFORMAT_KEY_CHANNEL_COUNT, &value)) {
        layout.channelCount = value;
    }
    // The key's constant needs a newer API level than the mod is built for.
    if (AMediaFormat_getInt32(format, "pcm-encoding", &value)) {
        layout.encoding = static_cast<PcmEncoding>(value);
    }
}

void appendDecoded(StereoAudio& audio, const uint8_t* bytes, std::size_t size, const PcmLayout& layout) {
    const std::span<const std::byte> data{reinterpret_cast<const std::byte*>(bytes), size};
    if (!appendPcm(audio, data, layout.encoding, layout.channelCount)) {
        throw unreadable("unsupported sample format " + std::to_string(static_cast<int>(layout.encoding)));
    }
    if (layout.sampleRate > 0 && audio.left.size() > static_cast<std::size_t>(layout.sampleRate) * maxSongSeconds) {
        throw UserError("The song is longer than 20 minutes.");
    }
}

// Selects the first audio track and returns its format.
Format selectAudioTrack(AMediaExtractor* extractor, std::string& mimeType) {
    const std::size_t trackCount = AMediaExtractor_getTrackCount(extractor);
    for (std::size_t track = 0; track < trackCount; track++) {
        Format format(AMediaExtractor_getTrackFormat(extractor, track), &AMediaFormat_delete);
        const char* mime = nullptr;
        if (AMediaFormat_getString(format.get(), AMEDIAFORMAT_KEY_MIME, &mime) && std::string(mime).starts_with("audio/")) {
            mimeType = mime;
            AMediaExtractor_selectTrack(extractor, track);
            return format;
        }
    }
    throw unreadable("no audio track");
}

bool isLongEnough(const StereoAudio& audio, const PcmLayout& layout, double wantedSeconds) {
    return static_cast<double>(audio.left.size()) >= wantedSeconds * layout.sampleRate;
}

// Moves to the start of the song's preview if the file tells how long the song is.
void seekToPreview(AMediaExtractor* extractor, AMediaFormat* format, double previewSeconds) {
    int64_t songMicroseconds = 0;
    if (!AMediaFormat_getInt64(format, AMEDIAFORMAT_KEY_DURATION, &songMicroseconds)) {
        return;
    }
    const double start = previewStart(static_cast<double>(songMicroseconds) / 1e6, previewSeconds);
    AMediaExtractor_seekTo(extractor, static_cast<int64_t>(start * 1e6), AMEDIAEXTRACTOR_SEEK_CLOSEST_SYNC);
}

// Uncompressed tracks (wav) need no codec: the extractor's samples are the PCM.
void readRawTrack(AMediaExtractor* extractor, const PcmLayout& layout, double wantedSeconds, StereoAudio& audio,
                  const CancellationToken& cancellation) {
    std::vector<uint8_t> buffer(1 << 20);
    ssize_t size = AMediaExtractor_readSampleData(extractor, buffer.data(), buffer.size());
    while (size >= 0 && !isLongEnough(audio, layout, wantedSeconds)) {
        cancellation.throwIfCancelled();
        appendDecoded(audio, buffer.data(), size, layout);
        AMediaExtractor_advance(extractor);
        size = AMediaExtractor_readSampleData(extractor, buffer.data(), buffer.size());
    }
}

struct DecodingRun {
    AMediaExtractor* extractor;
    AMediaCodec* codec;
    StereoAudio& audio;
    PcmLayout layout;
    double wantedSeconds;
    bool inputDone = false;
    bool outputDone = false;
};

// Returns whether a buffer was handed to the codec. Never waits.
bool feedInput(DecodingRun& run) {
    if (run.inputDone) {
        return false;
    }
    const ssize_t index = AMediaCodec_dequeueInputBuffer(run.codec, 0);
    if (index < 0) {
        return false;
    }
    std::size_t capacity = 0;
    uint8_t* buffer = AMediaCodec_getInputBuffer(run.codec, index, &capacity);
    const ssize_t size = AMediaExtractor_readSampleData(run.extractor, buffer, capacity);
    if (size < 0) {
        AMediaCodec_queueInputBuffer(run.codec, index, 0, 0, 0, AMEDIACODEC_BUFFER_FLAG_END_OF_STREAM);
        run.inputDone = true;
        return true;
    }
    AMediaCodec_queueInputBuffer(run.codec, index, 0, size, AMediaExtractor_getSampleTime(run.extractor), 0);
    AMediaExtractor_advance(run.extractor);
    return true;
}

// Returns whether the codec produced anything.
bool drainOutput(DecodingRun& run, int64_t timeoutMicroseconds) {
    AMediaCodecBufferInfo info{};
    const ssize_t index = AMediaCodec_dequeueOutputBuffer(run.codec, &info, timeoutMicroseconds);
    if (index == AMEDIACODEC_INFO_OUTPUT_FORMAT_CHANGED) {
        const Format format(AMediaCodec_getOutputFormat(run.codec), &AMediaFormat_delete);
        readLayout(format.get(), run.layout);
        return true;
    }
    if (index < 0) {
        return false;
    }
    if (info.size > 0) {
        std::size_t capacity = 0;
        const uint8_t* buffer = AMediaCodec_getOutputBuffer(run.codec, index, &capacity);
        appendDecoded(run.audio, buffer + info.offset, info.size, run.layout);
    }
    const bool isAtEnd = (info.flags & AMEDIACODEC_BUFFER_FLAG_END_OF_STREAM) != 0;
    run.outputDone = isAtEnd || isLongEnough(run.audio, run.layout, run.wantedSeconds);
    AMediaCodec_releaseOutputBuffer(run.codec, index, false);
    return true;
}

void decodeTrack(DecodingRun& run, const CancellationToken& cancellation) {
    int idleRounds = 0;
    while (!run.outputDone) {
        cancellation.throwIfCancelled();
        const bool fed = feedInput(run);
        // Waits only when the codec has enough input to work on.
        int64_t outputTimeout = bufferTimeoutMicroseconds;
        if (fed) {
            outputTimeout = 0;
        }
        const bool drained = drainOutput(run, outputTimeout);
        idleRounds++;
        if (fed || drained) {
            idleRounds = 0;
        }
        if (idleRounds > maxIdleRounds) {
            throw unreadable("the decoder stopped responding");
        }
    }
}

void decodeWithCodec(AMediaExtractor* extractor, AMediaFormat* format, const std::string& mimeType, const PcmLayout& layout,
                     double wantedSeconds, StereoAudio& audio, const CancellationToken& cancellation) {
    const Codec codec(AMediaCodec_createDecoderByType(mimeType.c_str()), &AMediaCodec_delete);
    if (!codec) {
        throw unreadable("no decoder for " + mimeType);
    }
    if (AMediaCodec_configure(codec.get(), format, nullptr, nullptr, 0) != AMEDIA_OK || AMediaCodec_start(codec.get()) != AMEDIA_OK) {
        throw unreadable("the decoder for " + mimeType + " did not start");
    }
    DecodingRun run{extractor, codec.get(), audio, layout, wantedSeconds};
    decodeTrack(run, cancellation);
    AMediaCodec_stop(codec.get());
    audio.sampleRate = run.layout.sampleRate;
    audio.channelCount = std::min(run.layout.channelCount, 2);
}

Extractor openSong(const FileDescriptor& file) {
    struct stat status{};
    if (file.descriptor < 0 || fstat(file.descriptor, &status) != 0) {
        throw unreadable("the file cannot be opened");
    }
    Extractor extractor(AMediaExtractor_new(), &AMediaExtractor_delete);
    if (AMediaExtractor_setDataSourceFd(extractor.get(), file.descriptor, 0, status.st_size) != AMEDIA_OK) {
        throw unreadable("unknown file type");
    }
    return extractor;
}

// Decodes the whole song unless only a preview is wanted.
StereoAudio decodeFile(const std::filesystem::path& songPath, const std::optional<double>& previewSeconds,
                       const CancellationToken& cancellation) {
    const FileDescriptor file(songPath);
    const Extractor extractor = openSong(file);
    std::string mimeType;
    const Format format = selectAudioTrack(extractor.get(), mimeType);

    PcmLayout layout;
    readLayout(format.get(), layout);
    StereoAudio audio;
    audio.sampleRate = layout.sampleRate;
    audio.channelCount = std::min(layout.channelCount, 2);
    logger.info("Decoding {} as {}, {} Hz, {} channels", songPath.string(), mimeType, layout.sampleRate, layout.channelCount);

    const double wantedSeconds = previewSeconds.value_or(std::numeric_limits<double>::infinity());
    if (previewSeconds) {
        seekToPreview(extractor.get(), format.get(), *previewSeconds);
    }
    if (mimeType == "audio/raw") {
        readRawTrack(extractor.get(), layout, wantedSeconds, audio, cancellation);
    } else {
        decodeWithCodec(extractor.get(), format.get(), mimeType, layout, wantedSeconds, audio, cancellation);
    }
    if (audio.sampleRate <= 0 || audio.left.empty()) {
        throw unreadable("the file holds no audio");
    }
    logger.info("Decoded {} frames at {} Hz", audio.left.size(), audio.sampleRate);
    return audio;
}

}

StereoAudio MediaDecoder::decode(const std::filesystem::path& songPath, const CancellationToken& cancellation) {
    if (isOggVorbisFile(songPath)) {
        return readVorbisFile(songPath, cancellation);
    }
    return decodeFile(songPath, std::nullopt, cancellation);
}

std::optional<double> MediaDecoder::songSeconds(const std::filesystem::path& songPath) {
    try {
        const FileDescriptor file(songPath);
        const Extractor extractor = openSong(file);
        std::string mimeType;
        const Format format = selectAudioTrack(extractor.get(), mimeType);
        int64_t microseconds = 0;
        if (AMediaFormat_getInt64(format.get(), AMEDIAFORMAT_KEY_DURATION, &microseconds)) {
            return static_cast<double>(microseconds) / 1e6;
        }
    } catch (const UserError& failure) {
        logger.info("No length of {}: {}", songPath.string(), failure.what());
    }
    return std::nullopt;
}

StereoAudio MediaDecoder::decodePreview(const std::filesystem::path& songPath, double previewSeconds,
                                        const CancellationToken& cancellation) {
    if (isOggVorbisFile(songPath)) {
        return readVorbisPreview(songPath, previewSeconds, cancellation);
    }
    return decodeFile(songPath, previewSeconds, cancellation);
}

}
