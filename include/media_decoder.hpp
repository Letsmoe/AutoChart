#pragma once

#include "autochart/audio.hpp"

namespace autochart {

// Decodes any format the headset's media codecs know (mp3, ogg, wav, m4a, flac, ...).
class MediaDecoder : public AudioDecoder {
public:
    StereoAudio decode(const std::filesystem::path& songPath, const CancellationToken& cancellation) override;
    // Decodes only the song's preview.
    StereoAudio decodePreview(const std::filesystem::path& songPath, double previewSeconds, const CancellationToken& cancellation);
};

}
