#include "autochart/vorbis_reader.hpp"

#include "autochart/errors.hpp"

#include <vorbis/vorbisfile.h>

#include <algorithm>
#include <cstdio>
#include <limits>

namespace autochart {
namespace {

constexpr int samplesPerRead = 4096;

std::FILE* openForReading(const std::filesystem::path& path) {
#ifdef _WIN32
    return _wfopen(path.c_str(), L"rb");
#else
    return std::fopen(path.c_str(), "rb");
#endif
}

class VorbisFile {
public:
    explicit VorbisFile(const std::filesystem::path& path) {
        std::FILE* opened = openForReading(path);
        if (opened == nullptr) {
            throw UserError("This file could not be read as audio.");
        }
        if (ov_open_callbacks(opened, &file, nullptr, 0, OV_CALLBACKS_DEFAULT) != 0) {
            std::fclose(opened);
            throw UserError("This file could not be read as audio.");
        }
    }

    VorbisFile(const VorbisFile&) = delete;

    ~VorbisFile() {
        ov_clear(&file);
    }

    OggVorbis_File file{};
};

// Vorbis puts the centre between left and right for 3 and for 5 or more channels.
int rightChannelIndex(int channelCount) {
    if (channelCount == 1) {
        return 0;
    }
    if (channelCount == 2 || channelCount == 4) {
        return 1;
    }
    return 2;
}

// Reads from the current position until the end or until there are enough samples.
StereoAudio readSamples(VorbisFile& vorbis, std::size_t maxSamples, const CancellationToken& cancellation) {
    const vorbis_info* info = ov_info(&vorbis.file, -1);
    const int channelCount = info->channels;
    const int rightIndex = rightChannelIndex(channelCount);
    StereoAudio audio{.sampleRate = static_cast<int>(info->rate), .channelCount = std::min(channelCount, 2), .left = {}, .right = {}};
    const ogg_int64_t sampleCount = ov_pcm_total(&vorbis.file, -1);
    if (sampleCount > 0) {
        const std::size_t expected = std::min(maxSamples, static_cast<std::size_t>(sampleCount));
        audio.left.reserve(expected);
        audio.right.reserve(expected);
    }

    float** samples = nullptr;
    int section = 0;
    while (audio.left.size() < maxSamples) {
        cancellation.throwIfCancelled();
        const long count = ov_read_float(&vorbis.file, &samples, samplesPerRead, &section);
        if (count == 0) {
            break;
        }
        const vorbis_info* current = ov_info(&vorbis.file, -1);
        if (current->channels != channelCount || current->rate != audio.sampleRate) {
            throw UserError("The song changes its audio format midway.");
        }
        // A negative count marks a gap in a damaged file; the next read continues after it.
        const long readable = std::max(0L, count);
        audio.left.insert(audio.left.end(), samples[0], samples[0] + readable);
        audio.right.insert(audio.right.end(), samples[rightIndex], samples[rightIndex] + readable);
    }
    return audio;
}

}

StereoAudio readVorbisFile(const std::filesystem::path& path, const CancellationToken& cancellation) {
    VorbisFile vorbis(path);
    return readSamples(vorbis, std::numeric_limits<std::size_t>::max(), cancellation);
}

StereoAudio readVorbisPreview(const std::filesystem::path& path, double previewSeconds, const CancellationToken& cancellation) {
    VorbisFile vorbis(path);
    const double songSeconds = ov_time_total(&vorbis.file, -1);
    if (songSeconds > 0) {
        ov_time_seek(&vorbis.file, previewStart(songSeconds, previewSeconds));
    }
    const double maxSamples = previewSeconds * static_cast<double>(ov_info(&vorbis.file, -1)->rate);
    return readSamples(vorbis, static_cast<std::size_t>(maxSamples), cancellation);
}

}
