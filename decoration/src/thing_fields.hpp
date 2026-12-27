#pragma once

#include "decoration/light_elements.hpp"

namespace autochart {

// What an element's copy, a stage object or a group is at a moment, before its groups change it.
struct FieldValues {
    Triple position{};
    Triple rotation{};
    Triple scale{1, 1, 1};
    Triple spacing{};
    float twist = 0;
    float radius = 0;
    // From one copy to the next.
    float degrees = 0;
    float brightness = 1;
    float glow = 1;
    ChannelColors color{};
    // By Field. A stage object keeps its own of what is not given.
    std::uint32_t given = 0;

    bool has(Field field) const {
        return (given >> static_cast<unsigned>(field) & 1) != 0;
    }
    void setGiven(Field field, bool isGiven);
};

// Cues for a thing: its own, or those a group gives to each of its members.
struct CueSource {
    const std::vector<FieldCues>* cues = nullptr;
    // Its place in the order in which a delay goes, and how many there are.
    std::size_t rank = 0;
    std::size_t count = 1;
};

// All fields of one thing over the song.
class ThingFields {
public:
    struct Rules {
        // Its place is at once where it goes. Light still fades.
        bool isCalm = false;
        // How many copies share its degrees.
        int copies = 1;
    };

    // Of cues that begin together, those of the last source count. They have to outlive this.
    ThingFields(const FieldValues& rest, const std::vector<CueSource>& sources, const Rules& rules);

    void updatePlace(double beat, const PathPool& paths);
    void updateLight(double beat, const PathPool& paths);

    const FieldValues& values() const {
        return now;
    }
    // They grow whenever something may have changed.
    std::uint32_t placeVersion() const {
        return places;
    }
    std::uint32_t lightVersion() const {
        return lights;
    }
    bool hasBrightnessCues() const;

private:
    template <std::size_t width>
    struct FieldTrack {
        Field field;
        CueTrack<width> track;
    };

    void addTrack(Field field, std::vector<StepTrain> trains, const Rules& rules);
    void take(const FieldTrack<1>& changed);
    void take(const FieldTrack<3>& changed);
    void take(const FieldTrack<colorWidth>& changed);

    FieldValues now;
    std::vector<FieldTrack<3>> triples;
    std::vector<FieldTrack<1>> placeNumbers;
    std::vector<FieldTrack<1>> lightNumbers;
    std::vector<FieldTrack<colorWidth>> colors;
    std::uint32_t places = 1;
    std::uint32_t lights = 1;
};

}
