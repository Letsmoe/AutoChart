#include "windows_decoder.hpp"

#include "autochart/errors.hpp"
#include "com_objects.hpp"

#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>

#include <algorithm>
#include <span>

namespace autochart::pc {
namespace {

constexpr DWORD audioStream = MF_SOURCE_READER_FIRST_AUDIO_STREAM;

class MediaFoundation {
public:
    MediaFoundation() {
        check(MFStartup(MF_VERSION, MFSTARTUP_LITE), "MFStartup");
    }
    MediaFoundation(const MediaFoundation&) = delete;
    ~MediaFoundation() {
        MFShutdown();
    }
};

// The samples in a buffer, for as long as this lives.
class LockedSamples {
public:
    explicit LockedSamples(IMFSample& sample) {
        check(sample.ConvertToContiguousBuffer(&buffer), "ConvertToContiguousBuffer");
        check(buffer->Lock(&bytes, nullptr, &size), "Lock");
    }
    LockedSamples(const LockedSamples&) = delete;
    ~LockedSamples() {
        buffer->Unlock();
    }

    std::span<const float> samples() const {
        return {reinterpret_cast<const float*>(bytes), size / sizeof(float)};
    }

private:
    ComPtr<IMFMediaBuffer> buffer;
    BYTE* bytes = nullptr;
    DWORD size = 0;
};

ComPtr<IMFSourceReader> openSong(const std::filesystem::path& path) {
    ComPtr<IMFSourceReader> reader;
    check(MFCreateSourceReaderFromURL(path.c_str(), nullptr, &reader), "MFCreateSourceReaderFromURL");
    check(reader->SetStreamSelection(MF_SOURCE_READER_ALL_STREAMS, FALSE), "SetStreamSelection");
    check(reader->SetStreamSelection(audioStream, TRUE), "SetStreamSelection");

    ComPtr<IMFMediaType> wanted;
    check(MFCreateMediaType(&wanted), "MFCreateMediaType");
    check(wanted->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Audio), "SetGUID");
    check(wanted->SetGUID(MF_MT_SUBTYPE, MFAudioFormat_Float), "SetGUID");
    check(reader->SetCurrentMediaType(audioStream, nullptr, wanted.Get()), "SetCurrentMediaType");
    return reader;
}

StereoAudio readSong(const std::filesystem::path& path, const CancellationToken& cancellation) {
    const ComPtr<IMFSourceReader> reader = openSong(path);
    ComPtr<IMFMediaType> format;
    check(reader->GetCurrentMediaType(audioStream, &format), "GetCurrentMediaType");
    UINT32 sampleRate = 0;
    UINT32 channelCount = 0;
    check(format->GetUINT32(MF_MT_AUDIO_SAMPLES_PER_SECOND, &sampleRate), "GetUINT32");
    check(format->GetUINT32(MF_MT_AUDIO_NUM_CHANNELS, &channelCount), "GetUINT32");

    StereoAudio audio{
        .sampleRate = static_cast<int>(sampleRate), .channelCount = std::min(static_cast<int>(channelCount), 2), .left = {}, .right = {}};
    DWORD flags = 0;
    while ((flags & MF_SOURCE_READERF_ENDOFSTREAM) == 0) {
        cancellation.throwIfCancelled();
        ComPtr<IMFSample> sample;
        check(reader->ReadSample(audioStream, 0, nullptr, &flags, nullptr, &sample), "ReadSample");
        if (sample) {
            appendInterleaved(audio, LockedSamples(*sample.Get()).samples(), static_cast<int>(channelCount));
        }
    }
    return audio;
}

}

StereoAudio decodeWithWindows(const std::filesystem::path& path, const CancellationToken& cancellation) {
    const ComThread thread;
    try {
        const MediaFoundation mediaFoundation;
        return readSong(path, cancellation);
    } catch (const WindowsFailure& failure) {
        throw UserError(std::string("This file could not be read as audio. (") + failure.what() + ")");
    }
}

}
