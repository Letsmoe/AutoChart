#pragma once

#include "autochart/song_library.hpp"
#include "autochart/stage_colors.hpp"
#include "ffmpeg_decoder.hpp"

#include <filesystem>
#include <string>
#include <vector>

namespace autochart {

// A small copy of a picture, or of the one inside a song file. Empty if there is none.
inline std::vector<Color> picturePixels(const std::filesystem::path& file) {
    const std::string raw = outputOf("ffmpeg -nostdin -v quiet -i " + shellQuoted(file.string()) +
                                     " -map 0:v:0 -vf scale=48:48 -frames:v 1 -f rawvideo -pix_fmt rgb24 -");
    std::vector<Color> pixels;
    for (std::size_t index = 0; index + 2 < raw.size(); index += 3) {
        const auto part = [&](std::size_t offset) { return static_cast<unsigned char>(raw[index + offset]) / 255.0; };
        pixels.push_back(Color{.red = part(0), .green = part(1), .blue = part(2)});
    }
    return pixels;
}

// Of the picture next to the song, else of the one inside it, as on the headset.
inline std::vector<Color> songCoverPixels(const std::filesystem::path& song) {
    return picturePixels(findSidecarCover(song).value_or(song));
}

}
