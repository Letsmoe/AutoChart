#pragma once

#include "autochart/audio.hpp"

namespace autochart::pc {

// Reads Ogg Vorbis, MP3, FLAC and WAV itself and leaves everything else to Windows.
class SongDecoder : public AudioDecoder {
public:
    // Throws UserError and GenerationCancelled.
    StereoAudio decode(const std::filesystem::path& songPath, const CancellationToken& cancellation) override;
};

// The part of the song the player hears in the menu.
StereoAudio decodePreview(const std::filesystem::path& songPath, double seconds, const CancellationToken& cancellation);

}
