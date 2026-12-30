#pragma once

#include "autochart/play_recording.hpp"

#include <array>
#include <cstddef>
#include <optional>
#include <span>
#include <vector>

// A recorded play shown beside the player's own.
namespace autochart {

struct GhostSabers {
    PlayPose left;
    PlayPose right;
};

// Empty before the first frame, after the last one and in gaps of the recording.
std::optional<GhostSabers> ghostSabersAt(const std::vector<PlayFrame>& frames, double seconds);

// The swings of a player of the other handedness, who also gets the level mirrored.
void mirrorSabers(std::vector<PlayFrame>& frames);

// Metres to raise the ghost so that it cuts where this player's notes are. The heights are those of the bottom,
// middle and top row. 0 if the recording has too few cuts to tell.
float heightShift(const std::vector<PlayEvent>& events, const std::array<float, 3>& rowHeights);

// How the score of a recording grows over the song.
class ScoreTimeline {
public:
    // Counts the notes that are due from fromSeconds on, as a level that starts there does.
    ScoreTimeline(const PlayRecording& recording, double fromSeconds);
    int scoreAt(double seconds) const;

private:
    struct Step {
        double seconds = 0;
        int score = 0;
    };

    std::vector<Step> steps;
};

// Such as "+1234". Writes without allocating and returns how many characters it wrote.
std::size_t writeDifference(int difference, std::span<char16_t> text);

}
