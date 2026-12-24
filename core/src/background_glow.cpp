#include "autochart/background_glow.hpp"

#include "autochart/light_director.hpp"

#include <utility>

namespace autochart {
namespace {

constexpr double fadeSeconds = 1;
// Within a part the glow drifts to another colour or brightness for as long.
constexpr double driftSeconds = 6;
constexpr double dimmedShare = 0.65;

class GlowWriter {
public:
    GlowWriter(const SongPlan& plan, int framesPerSecond)
        : plan(plan),
          framesPerSecond(framesPerSecond),
          fadeFrames(static_cast<int>(fadeSeconds * framesPerSecond)),
          driftFrames(static_cast<int>(driftSeconds * framesPerSecond)) {}

    std::vector<LightEvent> write() {
        for (std::size_t part = 0; part < plan.parts.size(); part++) {
            writePart(part);
        }
        return std::move(events);
    }

private:
    // A part too short to fade in and out keeps what was before it.
    void writePart(std::size_t index) {
        const SongPart& part = plan.parts[index];
        if (index == 0 || goesDarkBefore(plan, index)) {
            startDark(part);
        }
        const bool endsDark = index + 1 == plan.parts.size() || goesDarkBefore(plan, index + 1);
        int endFrame = part.endFrame;
        int litUntil = part.endFrame;
        if (endsDark) {
            endFrame = darkFrameAfter(index);
            litUntil = endFrame - fadeFrames;
        }
        drift(part, litUntil);
        if (endsDark) {
            goDark(litUntil, endFrame);
        }
    }

    int darkFrameAfter(std::size_t index) const {
        if (index + 1 == plan.parts.size()) {
            return plan.parts[index].endFrame;
        }
        return darkFrom(plan, index + 1, framesPerSecond);
    }

    void startDark(const SongPart& part) {
        LightEffect effect = LightEffect::Transition;
        if (events.empty()) {
            effect = LightEffect::On;
        }
        add(part.firstFrame, partLook(part, 0).mainColor, effect, 0);
    }

    void drift(const SongPart& part, int litUntil) {
        bool isTurned = false;
        for (int frame = part.firstFrame + fadeFrames; frame <= litUntil; frame += driftFrames) {
            const double progress = static_cast<double>(frame - part.firstFrame) / (part.endFrame - part.firstFrame);
            const PartLook look = partLook(part, progress);
            LightColor color = look.mainColor;
            double brightness = look.brightness;
            if (isTurned) {
                brightness *= dimmedShare;
            }
            if (isTurned && look.usesBothColors) {
                color = otherColor(color);
            }
            add(frame, color, LightEffect::Transition, brightness);
            isTurned = !isTurned;
        }
    }

    // Holds the glow until the fade starts.
    void goDark(int fadeFrame, int darkFrame) {
        const LightEvent last = events.back();
        const LightColor color = lightColor(last.value);
        if (last.frame < fadeFrame) {
            add(fadeFrame, color, LightEffect::Transition, last.brightness);
        }
        if (last.frame < darkFrame) {
            add(darkFrame, color, LightEffect::Transition, 0);
        }
    }

    void add(int frame, LightColor color, LightEffect effect, double brightness) {
        events.push_back(LightEvent{frame, BackLights, lightValue(color, effect), brightness});
    }

    const SongPlan& plan;
    int framesPerSecond;
    int fadeFrames;
    int driftFrames;
    std::vector<LightEvent> events;
};

}

std::vector<LightEvent> backgroundGlow(const SongPlan& plan, int framesPerSecond) {
    return GlowWriter(plan, framesPerSecond).write();
}

}
