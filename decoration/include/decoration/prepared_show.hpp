#pragma once

#include "decoration/flash_guard.hpp"
#include "decoration/show_scene.hpp"
#include "decoration/tempo_map.hpp"

#include <filesystem>
#include <memory>
#include <string>

namespace autochart {

// A show that is ready to be played.
struct PreparedShow {
    ShowScene scene;
    FlashLimit limit;
    TempoMap tempo;

    // Whether it ever changes the brightness of the whole stage, or its fog.
    bool changesBrightness() const;
    bool changesFog() const;
};

struct ShowRequest {
    std::filesystem::path levelFolder;
    // As the level's Info.dat names them.
    std::string characteristic;
    std::string difficulty;
    double beatsPerMinute = 120;
    // For players who want fewer effects.
    bool isCalm = false;
};

// Reads the show of a difficulty; null if it has none. Works on any thread. Throws UserError.
std::unique_ptr<PreparedShow> prepareShow(const ShowRequest& request);

}
