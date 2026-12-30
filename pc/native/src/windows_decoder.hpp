#pragma once

#include "autochart/audio.hpp"

namespace autochart::pc {

// Decodes with Media Foundation. Which kinds of files it reads depends on the system.
StereoAudio decodeWithWindows(const std::filesystem::path& path, const CancellationToken& cancellation);

}
