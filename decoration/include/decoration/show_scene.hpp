#pragma once

#include "decoration/element_light.hpp"
#include "decoration/element_placement.hpp"

#include <memory>
#include <span>

namespace autochart {

// One colour channel of a copy at a moment.
struct ChannelShine {
    Rgb rgb{};
    ShapeEffect effect = ShapeEffect::None;
    // Where the effect is, from 0 to 1.
    float run = 0;

    bool operator==(const ChannelShine&) const = default;
};

// One of the things that are drawn, as it is at a moment.
struct ShownCopy {
    // Index into elementKinds.
    std::size_t kind = 0;
    Look look = Look::Light;
    std::size_t channelCount = 1;
    // In the site's coordinates. Of a copy that is not there, it is out of date, like all below.
    Affine matrix = unmoved;
    // Square metres that a thing one metre large covers, as the mean of what is seen from its three sides.
    float area = 0;
    // 0 if it is not there.
    float brightness = 0;
    float glow = 1;
    // Its brightness is part of them. A copy with one channel has the same light in the second one.
    std::array<ChannelShine, maxChannels> channels{};
    // They grow whenever the matrix or the light may have changed.
    std::uint32_t placeVersion = 0;
    std::uint32_t lightVersion = 0;
};

// What the show makes of a part of the game's stage, or of one of its duplicates. What is missing stays as it is.
struct StagePart {
    // Of the show's elements.
    std::size_t element = 0;
    int copy = 0;
    std::optional<Triple> position;
    std::optional<Triple> rotation;
    std::optional<Triple> scale;
    // What its groups move it by.
    Affine around = unmoved;
    std::optional<float> brightness;
    std::optional<float> glow;
    std::optional<Rgb> color;
};

// Of all lights and the fog of the stage. What is missing stays as it is.
struct StageMood {
    float brightness = 1;
    std::optional<float> fogDensity;
    std::optional<float> fogOffset;
    std::optional<float> fogFloor;
    std::optional<float> fogHeight;
};

// A light show at any moment, before the flash limit: where every copy of every element is and how it shines. It
// follows from the beat alone; going on from the last beat is quickest.
class ShowScene {
public:
    // In a calm scene nothing moves by itself and every place is at once where it goes. Light still fades.
    ShowScene(ElementShow show, bool isCalm);
    ~ShowScene();
    ShowScene(ShowScene&&) noexcept;
    ShowScene& operator=(ShowScene&&) noexcept;

    void update(const SongMoment& moment, const StageLights& lights, const StageTurns& turns);

    const ElementShow& show() const;
    std::span<const ShownCopy> copies() const;
    std::span<const StagePart> stageParts() const;
    const StageMood& stageMood() const;

private:
    class Player;
    std::unique_ptr<Player> player;
};

}
