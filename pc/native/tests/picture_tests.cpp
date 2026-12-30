// Run from the project root, with the songs that pc/scripts/test-native.sh makes.
#include "covers.hpp"
#include "embedded_picture.hpp"
#include "testing.hpp"

#include <algorithm>
#include <cmath>
#include <fstream>

namespace fs = std::filesystem;
using namespace autochart;

namespace {

const fs::path songs = "build/pc/test-songs";
const fs::path work = "build/pc/test-work/covers";

// The test picture is orange: red 1, green 0.5, blue 0.
bool isOrange(const Color& color) {
    return std::abs(color.red - 1) < 0.05 && std::abs(color.green - 0.5) < 0.05 && std::abs(color.blue) < 0.05;
}

}

TEST(picturesInsideSongsBecomeCovers) {
    fs::remove_all(work);
    fs::create_directories(work);
    for (const char* name : {"tone.mp3", "tone-id3v24.mp3", "tone.flac", "tone.ogg", "tone.m4a"}) {
        const fs::path cover = work / (std::string(name) + ".jpg");
        if (!pc::writeCover(songs / name, cover)) {
            throw std::runtime_error(std::string("no cover in ") + name);
        }
        const std::vector<Color> pixels = pc::coverPixels(cover);
        CHECK(pixels.size() == 48 * 48);
        CHECK(std::ranges::all_of(pixels, isOrange));
    }
}

TEST(songsWithoutPictureHaveNoCover) {
    CHECK(!pc::writeCover(songs / "tone.wav", work / "none.jpg"));
    CHECK(!fs::exists(work / "none.jpg"));
    CHECK(!pc::writeCover(songs / "missing.mp3", work / "none.jpg"));
}

TEST(damagedTagsAreReadWithoutHarm) {
    fs::create_directories(work);
    for (const char* name : {"tone.mp3", "tone.flac", "tone.ogg", "tone.m4a"}) {
        std::ifstream file(songs / name, std::ios::binary);
        std::string content(3000, ' ');
        file.read(content.data(), static_cast<std::streamsize>(content.size()));
        for (std::size_t place = 4; place < 600; place += 7) {
            std::string damaged = content;
            damaged[place] = static_cast<char>(0xFF);
            std::ofstream(work / "damaged", std::ios::binary).write(damaged.data(), static_cast<std::streamsize>(damaged.size()));
            (void)pc::embeddedPicture(work / "damaged");
        }
    }
}
