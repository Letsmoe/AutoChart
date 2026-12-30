#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace autochart {

// Metres.
using PlayPoint = std::array<float, 3>;

struct PlayPose {
    PlayPoint position{};
    // A quaternion: x, y, z, w.
    std::array<float, 4> rotation{0, 0, 0, 1};
};

struct PlayFrame {
    // Song time, which goes up from frame to frame.
    double seconds = 0;
    PlayPose head;
    PlayPose leftSaber;
    PlayPose rightSaber;
};

// Numbered as in the file.
enum class PlayEventKind : std::uint8_t { Cut, BadCut, Miss, Bomb, WallStart };

struct PlayEvent {
    PlayEventKind kind = PlayEventKind::Cut;
    // Of a chain, behind its head.
    bool isLink = false;
    // 0 left, 1 right.
    int color = 0;
    int column = 0;
    int row = 0;
    // When the note was due and when it was hit, in song time.
    float noteSeconds = 0;
    float seconds = 0;
    float saberSpeed = 0;
    PlayPoint cutPoint{};
    float cutDistance = 0;
    // Shares of a full swing, 0 to 1.
    float beforeRating = 0;
    float afterRating = 0;
};

// A finished level of the site.
struct PlayRecording {
    // The SHA-256 of the level's zip, which names its version.
    std::string levelHash;
    std::string characteristic;
    std::string difficulty;
    int score = 0;
    bool isLeftHanded = false;
    std::string modVersion;
    std::string gameVersion;
    std::vector<PlayFrame> frames;
    std::vector<PlayEvent> events;
};

// The site takes at most 60 frames a second.
bool isFrameDue(const std::vector<PlayFrame>& frames, double seconds);

// How a play waits on the headset: all but the site's ticket, not compressed.
std::string waitingPlay(const PlayRecording& recording);

// The file for the site. Empty if the waiting play is damaged.
std::optional<std::string> playFile(const std::string& waiting, const std::string& ticket);

inline constexpr std::size_t maxPlayFileBytes = 3'000'000;

// Reads a file of the site, which holds what somebody else sent. Empty if it is damaged or too large.
std::optional<PlayRecording> readPlayFile(std::span<const std::byte> file);

}
