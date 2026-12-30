#pragma once

#include <filesystem>
#include <vector>

namespace autochart::pc {

using Bytes = std::vector<unsigned char>;

// The file of the picture inside an MP3, FLAC, Ogg Vorbis or MP4 song. Empty if there is none.
Bytes embeddedPicture(const std::filesystem::path& song);

}
