#pragma once

#include "autochart/audio.hpp"

#include <filesystem>

namespace autochart {

// Decodes an Ogg Vorbis file in this process, several times faster than the headset's media service.
StereoAudio readVorbisFile(const std::filesystem::path& path, const CancellationToken& cancellation);

// Decodes only the song's preview.
StereoAudio readVorbisPreview(const std::filesystem::path& path, double previewSeconds, const CancellationToken& cancellation);

}
