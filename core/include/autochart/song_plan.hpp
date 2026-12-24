#pragma once

#include <span>
#include <string_view>
#include <vector>

namespace autochart {

// Log-mel levels of a song. A frame's bands start at every framePitch-th value.
struct MusicFrames {
    std::span<const float> values;
    int framePitch = 0;
    int bandCount = 0;
    int framesPerSecond = 100;

    int frameCount() const {
        return static_cast<int>(values.size()) / framePitch;
    }
};

enum class PartKind { Quiet, Steady, BuildUp, Peak };

std::string_view partKindName(PartKind kind);

struct SongPart {
    int firstFrame = 0;
    int endFrame = 0;
    PartKind kind = PartKind::Steady;
    // The part comes in clearly louder than what was before it.
    bool startsWithDrop = false;
    // Parts of one kind that sound alike have the same number, counted from 0.
    int look = 0;
    // From the song's quiet level, 0, to its loud one, 1.
    double intensity = 0;
};

// What sets a song apart from others.
struct SongCharacter {
    // Beats and other attacks per second.
    double pace = 0;
    // How strong high sounds are beside low ones.
    double brightness = 0;
    // How far quiet and loud moments are apart.
    double contrast = 0;
};

struct SongPlan {
    // In time order; each starts where the one before ends.
    std::vector<SongPart> parts;
    SongCharacter character;
    // The first beat that begins a bar, of the beats the plan was made with.
    int firstBarBeat = 0;
};

constexpr int beatsPerBar = 4;

// Splits a song where its sound changes, at the starts of bars if the frames of its beats are given. The same song
// always gets the same plan.
SongPlan planSong(const MusicFrames& music, const std::vector<int>& beats = {});

}
