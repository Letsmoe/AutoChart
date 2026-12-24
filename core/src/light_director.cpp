#include "autochart/light_director.hpp"

#include "autochart/background_glow.hpp"

#include <algorithm>
#include <iterator>
#include <utility>

namespace autochart {
namespace {

// Before a drop the stage goes dark for this long, so that the flash limit never holds the drop back. Every other
// part starts after a blink.
constexpr double darkSecondsBeforeDrop = 1.1;
constexpr double blinkSeconds = 0.1;
// The part's entrance stands alone for as long.
constexpr double entranceSeconds = 0.08;
constexpr double fadedSeconds = 0.9;
constexpr double ringPauseSeconds = 0.8;
constexpr int fastestLasers = 12;
constexpr double maxBrightness = 1.2;

using GroupOrder = std::array<int, drivenGroupCount>;

constexpr std::array<GroupOrder, 4> quietOrders{{
    {CentreLights, RingLights, LeftLasers, RightLasers},
    {LeftLasers, RightLasers, CentreLights, RingLights},
    {RingLights, LeftLasers, RightLasers, CentreLights},
    {CentreLights, RightLasers, LeftLasers, RingLights},
}};
constexpr GroupOrder steadyOrder{RingLights, LeftLasers, CentreLights, RightLasers};
constexpr GroupOrder buildUpOrder{CentreLights, RingLights, LeftLasers, RightLasers};
constexpr GroupOrder peakOrder{RingLights, LeftLasers, RightLasers, CentreLights};

GroupOrder rotated(GroupOrder order, int steps) {
    std::rotate(order.begin(), order.begin() + steps % order.size(), order.end());
    return order;
}

PartLook quietLook(int look) {
    return PartLook{.groups = quietOrders[look % quietOrders.size()],
                    .groupCount = 2,
                    .maxChanges = 1,
                    .maxLit = 1,
                    .brightness = 0.5,
                    .maxLaserSpeed = 1,
                    .sureness = 1.2};
}

PartLook steadyLook(int look) {
    return PartLook{.groups = rotated(steadyOrder, look),
                    .groupCount = 3,
                    .maxChanges = 2,
                    .maxLit = 2,
                    .brightness = 0.8,
                    .maxLaserSpeed = 5,
                    .usesBothColors = true,
                    .flashes = true,
                    .movesRings = true};
}

// Grows from one dim group to the whole stage.
PartLook buildUpLook(double progress) {
    const int groupCount = 1 + static_cast<int>(progress * drivenGroupCount);
    return PartLook{.groups = buildUpOrder,
                    .groupCount = std::min(drivenGroupCount, groupCount),
                    .maxChanges = 2,
                    .maxLit = std::min(drivenGroupCount - 1, groupCount),
                    .brightness = 0.35 + 0.55 * progress,
                    .maxLaserSpeed = 1 + static_cast<int>(6 * progress),
                    .flashes = progress >= 0.5,
                    .movesRings = progress >= 0.5,
                    .sureness = 1 - 0.25 * progress};
}

PartLook peakLook() {
    return PartLook{.groups = peakOrder,
                    .groupCount = drivenGroupCount,
                    .maxChanges = 3,
                    .maxLit = 3,
                    .brightness = 1,
                    .maxLaserSpeed = fastestLasers,
                    .usesBothColors = true,
                    .flashes = true,
                    .movesRings = true,
                    .sureness = 0.85};
}

PartLook normalLook(const SongPart& part, double progress) {
    switch (part.kind) {
        case PartKind::Quiet:
            return quietLook(part.look);
        case PartKind::Steady:
            return steadyLook(part.look);
        case PartKind::BuildUp:
            return buildUpLook(progress);
        case PartKind::Peak:
            break;
    }
    return peakLook();
}

int laserSide(int type) {
    return type - LeftLaserSpeed;
}

}

LightColor otherColor(LightColor color) {
    if (color == LightColor::Red) {
        return LightColor::Blue;
    }
    return LightColor::Red;
}

bool goesDarkBefore(const SongPlan& plan, std::size_t part) {
    const bool isPeak = plan.parts[part].kind == PartKind::Peak;
    const bool followsPeak = part > 0 && plan.parts[part - 1].kind == PartKind::Peak;
    return plan.parts[part].startsWithDrop || isPeak != followsPeak;
}

// The song's first part has nothing before it.
int darkFrom(const SongPlan& plan, std::size_t part, int framesPerSecond) {
    double seconds = blinkSeconds;
    if (plan.parts[part].startsWithDrop) {
        seconds = darkSecondsBeforeDrop;
    }
    return std::max(0, plan.parts[part].firstFrame - static_cast<int>(seconds * framesPerSecond));
}

PartLook partLook(const SongPart& part, double progress) {
    PartLook look = normalLook(part, progress);
    if (part.look % 2 == 1) {
        look.mainColor = LightColor::Blue;
    }
    return look;
}

LightDirector::LightDirector(const SongPlan& plan, int framesPerSecond, unsigned seed)
    : plan(plan),
      framesPerSecond(framesPerSecond),
      random(seed),
      flashGuard(flashLimit, framesPerSecond),
      lastRingFrame(-static_cast<int>(ringPauseSeconds * framesPerSecond)) {}

std::vector<int> LightDirector::momentsAmong(const std::vector<OnsetPeak>& peaks, double threshold) const {
    std::vector<int> frames;
    for (const OnsetPeak& peak : peaks) {
        if (!belongsToCue(peak.frame) && peak.probability >= threshold * lookAt(peak.frame).sureness) {
            frames.push_back(peak.frame);
        }
    }
    return frames;
}

// The wishes are shuffled because a part may allow only some of them.
void LightDirector::direct(int frame, std::vector<LightEvent> wishes) {
    enterPartsUntil(frame);
    momentFrame = frame;
    momentLook = lookAt(frame);
    changedGroups.clear();
    std::shuffle(wishes.begin(), wishes.end(), random);
    std::stable_partition(wishes.begin(), wishes.end(), [](const LightEvent& wish) { return wish.type < lightGroupCount; });
    for (const LightEvent& wish : wishes) {
        fulfil(wish);
    }
    thinOut();
}

std::vector<LightEvent> LightDirector::finish() {
    if (!plan.parts.empty()) {
        enterPartsUntil(plan.parts.back().endFrame);
    }
    const std::vector<LightEvent> glow = backgroundGlow(plan, framesPerSecond);
    std::vector<LightEvent> show;
    std::merge(lights.begin(), lights.end(), glow.begin(), glow.end(), std::back_inserter(show),
               [](const LightEvent& first, const LightEvent& second) { return first.frame < second.frame; });
    return show;
}

void LightDirector::fulfil(const LightEvent& wish) {
    if (wish.type < lightGroupCount) {
        changeLight(wish);
        return;
    }
    if (wish.type == RingSpin || wish.type == RingZoom) {
        moveRings(wish);
        return;
    }
    turnLasers(wish);
}

// Where the flash limit forbids another flash, the light goes out instead.
void LightDirector::changeLight(const LightEvent& wish) {
    if (static_cast<int>(changedGroups.size()) >= momentLook.maxChanges) {
        return;
    }
    const std::optional<int> group = groupFor(wish.type);
    if (!group) {
        return;
    }
    changedGroups.push_back(*group);
    const LightEvent event{momentFrame, *group, valueFor(wish.value, *group), momentLook.brightness};
    if (wish.value == lightsOff || !flashGuard.permits(event)) {
        switchOff(*group, momentFrame);
        return;
    }
    write(event);
}

void LightDirector::moveRings(const LightEvent& wish) {
    if (momentLook.movesRings && momentFrame - lastRingFrame >= ringPauseSeconds * framesPerSecond) {
        write(wish);
    }
}

// Only where it shows.
void LightDirector::turnLasers(const LightEvent& wish) {
    const int side = laserSide(wish.type);
    const int speed = std::min(wish.value, momentLook.maxLaserSpeed);
    if (speed != laserSpeeds[side] && isLit(LeftLasers + side, momentFrame)) {
        write(LightEvent{momentFrame, wish.type, speed});
    }
}

// A wish for a group that the part lacks goes to the dark group that has waited the longest.
std::optional<int> LightDirector::groupFor(int wishedGroup) const {
    if (isFree(wishedGroup)) {
        return wishedGroup;
    }
    std::optional<int> longestDark;
    for (int group = 0; group < lightGroupCount; group++) {
        if (!isFree(group) || isLit(group, momentFrame)) {
            continue;
        }
        if (!longestDark || groups[group].sinceFrame < groups[*longestDark].sinceFrame) {
            longestDark = group;
        }
    }
    return longestDark;
}

bool LightDirector::isFree(int group) const {
    const auto end = momentLook.groups.begin() + momentLook.groupCount;
    return std::find(momentLook.groups.begin(), end, group) != end &&
           std::find(changedGroups.begin(), changedGroups.end(), group) == changedGroups.end();
}

int LightDirector::valueFor(int wishedValue, int group) const {
    if (wishedValue == lightsOff) {
        return lightsOff;
    }
    LightColor color = momentLook.mainColor;
    if (momentLook.usesBothColors) {
        color = lightColor(wishedValue);
    }
    LightEffect effect = lightEffect(wishedValue);
    if (effect == LightEffect::Flash && !momentLook.flashes) {
        effect = LightEffect::On;
    }
    const int value = lightValue(color, effect);
    if (value != groups[group].value || effect != LightEffect::On) {
        return value;
    }
    // Switching a lit light on would not show.
    return lightValue(color, LightEffect::Fade);
}

const SongPart& LightDirector::partAt(int frame) const {
    const auto next = std::upper_bound(plan.parts.begin(), plan.parts.end(), frame,
                                       [](int wanted, const SongPart& part) { return wanted < part.firstFrame; });
    return *std::prev(next);
}

PartLook LightDirector::lookAt(int frame) const {
    const SongPart& part = partAt(frame);
    const double progress = static_cast<double>(frame - part.firstFrame) / std::max(1, part.endFrame - part.firstFrame);
    return partLook(part, std::min(progress, 1.0));
}

bool LightDirector::belongsToCue(int frame) const {
    for (std::size_t part = 0; part < plan.parts.size(); part++) {
        if (frame >= darkFrom(plan, part, framesPerSecond) && frame < plan.parts[part].firstFrame + entranceSeconds * framesPerSecond) {
            return true;
        }
    }
    return false;
}

void LightDirector::enterPartsUntil(int frame) {
    while (enteredParts < plan.parts.size() && plan.parts[enteredParts].firstFrame <= frame) {
        enterPart(enteredParts);
        enteredParts++;
    }
}

void LightDirector::enterPart(std::size_t index) {
    const SongPart& part = plan.parts[index];
    const int darkFrame = darkFrom(plan, index, framesPerSecond);
    for (int group = 0; group < lightGroupCount; group++) {
        switchOff(group, darkFrame);
    }
    const bool isPeak = part.kind == PartKind::Peak;
    if (isPeak != hasPeakColors) {
        hasPeakColors = isPeak;
        write(LightEvent{(darkFrame + part.firstFrame) / 2, PeakColors, static_cast<int>(isPeak)});
    }
    lightEntrance(part, partLook(part, 0));
}

// A drop lights everything at once; other parts start with their leading groups.
void LightDirector::lightEntrance(const SongPart& part, const PartLook& look) {
    int groupCount = std::min({look.groupCount, look.maxLit, 1 + static_cast<int>(part.intensity * 3)});
    LightEffect effect = LightEffect::On;
    if (part.startsWithDrop) {
        groupCount = drivenGroupCount;
        effect = LightEffect::Flash;
        write(LightEvent{part.firstFrame, RingSpin, 0});
        write(LightEvent{part.firstFrame, RingZoom, 0});
    }
    for (int position = 0; position < groupCount; position++) {
        LightColor color = look.mainColor;
        if (look.usesBothColors && position % 2 == 1) {
            color = otherColor(color);
        }
        write(LightEvent{part.firstFrame, look.groups[position], lightValue(color, effect), look.brightness});
    }
    for (int type : {LeftLaserSpeed, RightLaserSpeed}) {
        write(LightEvent{part.firstFrame, type, (look.maxLaserSpeed + 1) / 2});
    }
}

void LightDirector::write(const LightEvent& event) {
    if (!flashGuard.permits(event)) {
        return;
    }
    flashGuard.record(event);
    lights.push_back(event);
    if (event.type < lightGroupCount) {
        groups[event.type] = GroupState{event.value, event.frame};
    }
    if (event.type == RingSpin || event.type == RingZoom) {
        lastRingFrame = event.frame;
    }
    if (event.type == LeftLaserSpeed || event.type == RightLaserSpeed) {
        laserSpeeds[laserSide(event.type)] = event.value;
    }
}

void LightDirector::switchOff(int group, int frame) {
    if (isLit(group, frame)) {
        write(LightEvent{frame, group, lightsOff});
    }
}

bool LightDirector::isLit(int group, int frame) const {
    const GroupState& state = groups[group];
    if (state.value == lightsOff) {
        return false;
    }
    return lightEffect(state.value) != LightEffect::Fade || frame - state.sinceFrame < fadedSeconds * framesPerSecond;
}

// Newly lit groups take over from those that have been lit the longest.
void LightDirector::thinOut() {
    std::vector<int> lit;
    for (int group = 0; group < lightGroupCount; group++) {
        if (isLit(group, momentFrame)) {
            lit.push_back(group);
        }
    }
    std::stable_sort(lit.begin(), lit.end(), [&](int first, int second) { return groups[first].sinceFrame < groups[second].sinceFrame; });
    for (int index = 0; index + momentLook.maxLit < static_cast<int>(lit.size()); index++) {
        switchOff(lit[index], momentFrame);
    }
}

}
