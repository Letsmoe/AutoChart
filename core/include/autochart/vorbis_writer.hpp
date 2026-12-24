#pragma once

#include "autochart/audio.hpp"

#include <filesystem>

namespace autochart {

// Whether the file is an Ogg stream carrying Vorbis, which the game plays as it is.
bool isOggVorbisFile(const std::filesystem::path& path);

void writeVorbisFile(const StereoAudio& audio, const std::filesystem::path& path, const CancellationToken& cancellation);

}
