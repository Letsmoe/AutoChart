#pragma once

#include "autochart/song_plan.hpp"

#include <array>
#include <optional>
#include <string>
#include <string_view>

namespace autochart {

// The game's stages that levels here can light.
enum class Stage {
    TheFirst,
    Origins,
    Triangle,
    Nice,
    BigMirror,
    Dragons,
    Panic,
    Timbaland,
    FitBeat,
    Bts,
    Billie,
    Kaleidoscope,
    Dragons2,
};

inline constexpr std::array<Stage, 13> allStages{Stage::TheFirst, Stage::Origins,      Stage::Triangle,  Stage::Nice,    Stage::BigMirror,
                                                 Stage::Dragons,  Stage::Panic,        Stage::Timbaland, Stage::FitBeat, Stage::Bts,
                                                 Stage::Billie,   Stage::Kaleidoscope, Stage::Dragons2};

// Whether the stage's lamps are lit one by one, see group_lights.hpp, instead of by the model's light events.
constexpr bool hasGroupLights(Stage stage) {
    return stage == Stage::Dragons2;
}

// What the player reads.
std::string_view stageName(Stage stage);

// Reads what stageName gives; nothing for any other text.
std::optional<Stage> stageNamed(std::string_view name);

// The name of the stage in the level's Info.dat.
std::string environmentName(Stage stage);

// The stage whose usual music is closest to the song, of those without group lights.
Stage fittingStage(const SongCharacter& song);

}
