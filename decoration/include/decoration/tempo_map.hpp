#pragma once

#include <string>
#include <string_view>
#include <vector>

namespace autochart {

struct TempoChange {
    double beat = 0;
    double beatsPerMinute = 0;
};

// Between beats and seconds, over the tempo changes of a difficulty.
class TempoMap {
public:
    // Beat 0 is second 0. The given tempo holds until the first change.
    explicit TempoMap(double beatsPerMinute, std::vector<TempoChange> changes = {});

    double beat(double seconds) const;
    double beatsPerMinuteAt(double beat) const;

private:
    struct Segment {
        double beat;
        double seconds;
        double beatsPerMinute;
    };

    std::vector<Segment> segments;
};

// The name of the file with a difficulty in a level's Info.dat, such as "Standard" and "ExpertPlus". Empty if the
// level does not list it. Throws UserError.
std::string difficultyFile(std::string_view infoFile, std::string_view characteristic, std::string_view difficulty);

// The tempo changes of a difficulty file of version 2 or 3. Throws UserError.
std::vector<TempoChange> readTempoChanges(std::string_view file);

}
