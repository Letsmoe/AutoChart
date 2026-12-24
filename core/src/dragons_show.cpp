#include "autochart/dragons_show.hpp"

#include "autochart/background_glow.hpp"
#include "autochart/light_director.hpp"

#include <algorithm>
#include <array>
#include <utility>

namespace autochart {
namespace {

using namespace dragons;

constexpr int beatsPerPhrase = 16;
// The laser fans within a phrase, in beats.
constexpr int firstFanBeat = 3;
constexpr int fanSpacing = 2;
constexpr double airShare = 0.5;
constexpr double restingEdge = 0.25;

// Distances along the track, as human maps for the stage use them.
constexpr double ringsAway = 7;
constexpr std::array<double, 3> ringPlaces{0, -1.88, -3.76};
constexpr double bigRingsFar = 4.5;
constexpr double bigRingsNear = 2.55;
constexpr double tileRise = 2;

// The lasers' angles: flat along the wall, closed to a bundle, and open to a fan.
constexpr double laserFlat = 270;
constexpr double laserBundle = 300;
constexpr double laserFan = 260;
constexpr double laserForward = 90;

constexpr std::array<int, 4> allLasers{LasersBottomLeft, LasersTopLeft, LasersTopRight, LasersBottomRight};
// Left and right.
constexpr std::array<std::array<int, 2>, 2> laserPairs{{
    {LasersBottomLeft, LasersTopLeft},
    {LasersTopRight, LasersBottomRight},
}};
constexpr std::array<int, 11> litGroups{RingLamps,      BigRings,         Spotlights,    RunwayLeft,     RunwayRight,      ParticlesLeft,
                                        ParticlesRight, LasersBottomLeft, LasersTopLeft, LasersTopRight, LasersBottomRight};

LightColor basicColor(LampColor color) {
    constexpr std::array<LightColor, 3> colors{LightColor::Red, LightColor::Blue, LightColor::White};
    return colors[static_cast<std::size_t>(color)];
}

LampColor alternating(int count) {
    if (count % 2 == 0) {
        return LampColor::First;
    }
    return LampColor::Second;
}

LampFilter section(int part, int partCount) {
    return LampFilter{LampFilter::Kind::Sections, partCount, part};
}

LampFilter every(int partCount, int part) {
    return LampFilter{LampFilter::Kind::Every, partCount, part};
}

class ShowWriter {
public:
    ShowWriter(const SongPlan& plan, const std::vector<int>& beats, int framesPerSecond)
        : plan(plan), beats(beats), framesPerSecond(framesPerSecond) {}

    GroupLights write() {
        setStage();
        lightAir();
        for (std::size_t part = 0; part < plan.parts.size(); part++) {
            writePart(part);
        }
        std::stable_sort(show.events.begin(), show.events.end(),
                         [](const LightEvent& first, const LightEvent& second) { return first.frame < second.frame; });
        sortByFrame(show.colors);
        sortByFrame(show.turns);
        sortByFrame(show.moves);
        return std::move(show);
    }

private:
    // A beat of the part that is being written.
    struct Beat {
        int frame = 0;
        // Counted from the part's start.
        int count = 0;
        double seconds = 0;
    };

    template <typename Event>
    static void sortByFrame(std::vector<Event>& events) {
        std::stable_sort(events.begin(), events.end(), [](const Event& first, const Event& second) { return first.frame < second.frame; });
    }

    void setStage() {
        for (int laser : allLasers) {
            turnLaser(0, laser, laserFlat, 0, Easing::Jump);
        }
        move(0, RingFrames, {MoveBox{.axis = Axis::Z, .steps = {{.distance = ringsAway}}}});
        move(0, BigRings, {MoveBox{.axis = Axis::Z, .steps = {{.distance = bigRingsFar}}}});
    }

    void lightAir() {
        for (LightEvent event : backgroundGlow(plan, framesPerSecond)) {
            event.type = Air;
            event.brightness *= airShare;
            show.events.push_back(event);
        }
    }

    void writePart(std::size_t index) {
        const SongPart& part = plan.parts[index];
        partEnd = part.endFrame;
        if (index + 1 < plan.parts.size()) {
            partEnd = darkFrom(plan, index + 1, framesPerSecond);
        }
        changeColorPair(index);
        for (const Beat& beat : beatsOf(part)) {
            writeBeat(part, beat);
        }
        switchOff(part.endFrame);
    }

    void changeColorPair(std::size_t index) {
        const bool isPeak = plan.parts[index].kind == PartKind::Peak;
        if (isPeak == hasPeakColors) {
            return;
        }
        hasPeakColors = isPeak;
        const int frame = (darkFrom(plan, index, framesPerSecond) + plan.parts[index].firstFrame) / 2;
        show.events.push_back(LightEvent{frame, PeakColors, static_cast<int>(isPeak)});
    }

    // Counted from the start of the bar in which the part begins. The song's very start belongs to setStage.
    std::vector<Beat> beatsOf(const SongPart& part) const {
        std::vector<Beat> found;
        int count = 0;
        for (std::size_t index = 0; index + 1 < beats.size(); index++) {
            const int length = beats[index + 1] - beats[index];
            const bool isInside = beats[index] > 0 && beats[index] >= part.firstFrame - length / 2 && beats[index] < partEnd - length / 2;
            if (isInside && found.empty()) {
                count = placeInBar(static_cast<int>(index));
            }
            if (isInside) {
                const int frame = std::max(beats[index], part.firstFrame);
                found.push_back(Beat{frame, count, static_cast<double>(length) / framesPerSecond});
                count++;
            }
        }
        return found;
    }

    int placeInBar(int beat) const {
        return (beat - plan.firstBarBeat + beatsPerBar) % beatsPerBar;
    }

    void writeBeat(const SongPart& part, const Beat& beat) {
        const double progress = static_cast<double>(beat.frame - part.firstFrame) / (part.endFrame - part.firstFrame);
        switch (part.kind) {
            case PartKind::Quiet:
                writeQuietBeat(part, beat);
                return;
            case PartKind::Steady:
                writeSteadyBeat(part, beat);
                return;
            case PartKind::BuildUp:
                writeBuildUpBeat(beat, progress);
                return;
            case PartKind::Peak:
                writePeakBeat(beat);
                return;
        }
    }

    void writeQuietBeat(const SongPart& part, const Beat& beat) {
        const int bar = beat.count / beatsPerBar;
        if (beat.count % beatsPerBar != 0) {
            return;
        }
        glowOuterEdges(beat, alternating(bar));
        if (part.look % 2 == 0) {
            breatheWalls(beat, 0.5, 12);
            return;
        }
        shineParticles(beat);
        if (bar % 2 == 0) {
            sweepSpotlights(beat, alternating(bar / 2), 0.6);
        }
    }

    // Two bars at a time share a colour, and something larger answers the edges at the start of each bar.
    void writeSteadyBeat(const SongPart& part, const Beat& beat) {
        const int phraseBeat = beat.count % 8;
        const int phrase = beat.count / 8;
        const LampColor color = alternating(phrase);
        pulseEdges(beat, color, 0.8);
        if (beat.count % beatsPerBar == 0) {
            showChevron(beat, color);
        }
        if (beat.count % 2 == 0) {
            sendDash(beat, color, beat.count / 2 % 2);
        }
        if (phraseBeat == beatsPerBar) {
            openWall(beat, laserPairs[phrase % 2], color);
        }
        if (phraseBeat == 0 && part.look % 2 == 1) {
            turnBigRings(beat, color, phrase);
        }
        if (phraseBeat == 0 && part.look % 2 == 0) {
            sweepSpotlights(beat, color, 0.8);
        }
    }

    // The walls open further with every bar, and the dashes come twice as often in the second half.
    void writeBuildUpBeat(const Beat& beat, double progress) {
        pulseEdges(beat, LampColor::White, 0.4 + 0.5 * progress);
        if (beat.count % beatsPerBar == 0) {
            breatheWalls(beat, 0.5 + 0.5 * progress, 8 + 22 * progress);
        }
        if (progress >= 0.5 || beat.count % 2 == 0) {
            runDash(beat, LampColor::White);
        }
    }

    // The rings have one colour for the whole phrase, and everything that answers them the other.
    void writePeakBeat(const Beat& beat) {
        const int phraseBeat = beat.count % beatsPerPhrase;
        const int phrase = beat.count / beatsPerPhrase;
        const LampColor answer = alternating(phrase + 1);
        if (phraseBeat == 0) {
            bringRings(beat, phrase);
            circleBigRings(beat, phrase);
        }
        if (phraseBeat == 0 || phraseBeat == 8) {
            rippleFloor(beat);
        }
        pulseEdges(beat, LampColor::White, 1);
        if (beat.count % beatsPerBar == 0) {
            showChevron(beat, answer);
        }
        if (beat.count % 2 == 0) {
            runDash(beat, answer);
        }
        const int sinceFirstFan = phraseBeat - firstFanBeat;
        if (sinceFirstFan >= 0 && sinceFirstFan % fanSpacing == 0 && phraseBeat < beatsPerPhrase - 2) {
            fireFan(beat, laserPairs[sinceFirstFan / fanSpacing % 2], answer);
        }
    }

    // The inner and the outer edges in turns, which fall back until their next pulse.
    void pulseEdges(const Beat& beat, LampColor color, double brightness) {
        std::array<int, 2> edges{InnerEdgeLeft, InnerEdgeRight};
        if (beat.count % 2 == 1) {
            edges = {OuterEdgeLeft, OuterEdgeRight};
        }
        for (int edge : edges) {
            light(beat.frame, edge, color, LightEffect::On, brightness);
            light(frameAfter(beat, 0.95), edge, color, LightEffect::Transition, restingEdge * brightness);
        }
    }

    void glowOuterEdges(const Beat& beat, LampColor color) {
        for (int edge : {OuterEdgeLeft, OuterEdgeRight}) {
            light(beat.frame, edge, color, LightEffect::Transition, 0.2);
            light(frameAfter(beat, 2), edge, color, LightEffect::Transition, 0.5);
        }
    }

    // Drifts from colour to colour. Together with the edges, a jump would flash the whole stage on every second beat.
    void showChevron(const Beat& beat, LampColor color) {
        LightEffect effect = LightEffect::Transition;
        if (beat.count == 0) {
            effect = LightEffect::On;
        }
        light(beat.frame, Chevron, color, effect, 1);
    }

    // Runs away from the player along every second lamp of the track.
    void sendDash(const Beat& beat, LampColor color, int half) {
        for (int runway : {RunwayLeft, RunwayRight}) {
            paint(
                beat.frame, runway,
                {ColorBox{
                    .lamps = section(half, 2), .delay = {2 * beat.seconds}, .steps = {{0, color, 1}, {2 * beat.seconds, color, 0, true}}}});
        }
    }

    // Along both halves of the track within the beat.
    void runDash(const Beat& beat, LampColor color) {
        const std::vector<ColorStep> steps{{0, color, 1}, {0.25 * beat.seconds, color, 0}};
        const Spread delay{0.7 * beat.seconds};
        for (int runway : {RunwayLeft, RunwayRight}) {
            paint(beat.frame, runway, {ColorBox{section(0, 2), delay, steps}, ColorBox{section(1, 2), delay, steps}});
        }
    }

    // Flat white beams that open and close again within a bar.
    void breatheWalls(const Beat& beat, double brightness, double degrees) {
        for (int laser : allLasers) {
            paint(beat.frame, laser,
                  {ColorBox{.steps = {{0, LampColor::White, 0.3 * brightness, true}, {beat.seconds, LampColor::White, brightness, true}}}});
            turn(beat.frame, laser,
                 {TurnBox{.delay = {0.025 * beat.seconds, Spread::Kind::PerLamp},
                          .axis = Axis::X,
                          .steps = {{0, laserFlat},
                                    {beat.seconds, laserFlat + degrees, Easing::EaseOut},
                                    {3.5 * beat.seconds, laserFlat, Easing::EaseInOut}}}});
        }
    }

    // Beam by beam, two walls of light that drift.
    void openWall(const Beat& beat, const std::array<int, 2>& lasers, LampColor color) {
        for (int laser : lasers) {
            paint(beat.frame, laser,
                  {ColorBox{.delay = {0.4 * beat.seconds},
                            .steps = {{0, color, 1}, {beat.seconds, color, 1}, {1.9 * beat.seconds, color, 0, true}}}});
            turn(beat.frame, laser,
                 {TurnBox{.degrees = {10}, .axis = Axis::X, .steps = {{0, laserFlat + 5}}},
                  TurnBox{.axis = Axis::Y, .steps = {{0, laserForward + 5}, {3 * beat.seconds, laserForward, Easing::EaseOut}}}});
        }
    }

    // A bundle that opens to a fan while it fades.
    void fireFan(const Beat& beat, const std::array<int, 2>& lasers, LampColor color) {
        for (int laser : lasers) {
            paint(beat.frame, laser,
                  {ColorBox{.delay = {0.125 * beat.seconds, Spread::Kind::PerLamp},
                            .steps = {{0, color, 1}, {2 * beat.seconds, color, 0, true}}}});
            turnLaser(beat.frame, laser, laserBundle, 0, Easing::Jump);
            turnLaser(frameAfter(beat, 2.75), laser, laserFan, 20, Easing::EaseOut);
        }
    }

    void sweepSpotlights(const Beat& beat, LampColor color, double brightness) {
        const double step = 0.125 * beat.seconds;
        paint(beat.frame, Spotlights,
              {ColorBox{.delay = {step, Spread::Kind::PerLamp},
                        .steps = {{0, color, brightness}, {1.75 * beat.seconds, color, brightness}, {3 * beat.seconds, color, 0, true}}}});
        std::array<double, 2> degrees{45, 315};
        if (color == LampColor::Second) {
            std::swap(degrees[0], degrees[1]);
        }
        turn(beat.frame, Spotlights,
             {TurnBox{.delay = {step, Spread::Kind::PerLamp},
                      .axis = Axis::X,
                      .steps = {{0, degrees[0]}, {3.5 * beat.seconds, degrees[1], Easing::EaseInOut}}}});
    }

    void shineParticles(const Beat& beat) {
        for (int particles : {ParticlesLeft, ParticlesRight}) {
            paint(beat.frame, particles,
                  {ColorBox{.steps = {{0, LampColor::White, 0.2, true}, {2 * beat.seconds, LampColor::White, 0.7, true}}}});
        }
    }

    // Half a turn in two bars, lit ring by ring.
    void turnBigRings(const Beat& beat, LampColor color, int phrase) {
        const double step = 0.25 * beat.seconds;
        paint(beat.frame, BigRings,
              {ColorBox{.delay = {step, Spread::Kind::PerLamp},
                        .steps = {{0, color, 0.8}, {2 * beat.seconds, color, 0.8}, {3.75 * beat.seconds, color, 0, true}}}});
        const double from = laserFlat + 180 * (phrase % 2);
        turn(beat.frame, BigRings,
             {TurnBox{.delay = {step, Spread::Kind::PerLamp},
                      .axis = Axis::Z,
                      .steps = {{0, normalized(from)}, {4 * beat.seconds, normalized(from + 180), Easing::EaseOut}}}});
        move(beat.frame, BigRings, {MoveBox{.axis = Axis::Z, .steps = {{.distance = bigRingsFar}}}});
    }

    // Three sets fly in on the first beats, spin twice, and leave one by one.
    void bringRings(const Beat& beat, int phrase) {
        const double seconds = beat.seconds;
        const LampColor color = alternating(phrase);
        const LampColor other = alternating(phrase + 1);
        paint(beat.frame, RingLamps,
              {ColorBox{.steps = {{0, LampColor::White, 1},
                                  {3 * seconds, other, 1},
                                  {4.5 * seconds, other, 0.7, true},
                                  {5 * seconds, color, 1},
                                  {6.5 * seconds, color, 0.7, true},
                                  {14 * seconds, color, 0, true}}}});
        std::vector<MoveBox> arrivals;
        std::vector<MoveBox> departures;
        for (std::size_t set = 0; set < ringPlaces.size(); set++) {
            const LampFilter lamps = section(static_cast<int>(set), static_cast<int>(ringPlaces.size()));
            const double start = set * seconds;
            arrivals.push_back(MoveBox{
                .lamps = lamps, .axis = Axis::Z, .steps = {{start, ringsAway}, {start + seconds, ringPlaces[set], Easing::SnapIn}}});
            departures.push_back(MoveBox{.lamps = lamps,
                                         .delay = {6 * seconds},
                                         .axis = Axis::Z,
                                         .steps = {{0, ringPlaces[set]}, {1.5 * seconds, ringsAway, Easing::EaseOut}}});
        }
        move(beat.frame, RingFrames, std::move(arrivals));
        move(frameAfter(beat, 7), RingFrames, std::move(departures));
        settleRings(beat, phrase);
        spinRings(frameAfter(beat, 5), seconds, phrase, TurnDirection::Clockwise);
        spinRings(frameAfter(beat, 7), seconds, phrase, TurnDirection::Counterclockwise);
    }

    void settleRings(const Beat& beat, int phrase) {
        const double way = 30 - 60 * (phrase % 2);
        std::vector<TurnBox> boxes;
        for (int set = 0; set < 3; set++) {
            const double degrees = 210 + 60 * set;
            boxes.push_back(TurnBox{.lamps = section(set, 3),
                                    .degrees = {30},
                                    .axis = Axis::Z,
                                    .steps = {{0, degrees}, {3 * beat.seconds, normalized(degrees + way), Easing::EaseOut}}});
        }
        turn(beat.frame, RingFrames, std::move(boxes));
    }

    void spinRings(int frame, double beatSeconds, int phrase, TurnDirection direction) {
        const double way = 30 - 60 * (phrase % 2);
        std::vector<TurnBox> boxes;
        for (int set = 0; set < 3; set++) {
            boxes.push_back(TurnBox{.lamps = section(set, 3),
                                    .delay = {0.06 * beatSeconds, Spread::Kind::PerLamp},
                                    .degrees = {30},
                                    .axis = Axis::Z,
                                    .steps = {{0, normalized(210 + 60 * set + way), Easing::SnapIn, direction, 1}}});
        }
        turn(frame, RingFrames, std::move(boxes));
    }

    // Around the player for the whole phrase, every second ring the other way.
    void circleBigRings(const Beat& beat, int phrase) {
        const double seconds = beat.seconds;
        const LampColor color = alternating(phrase);
        const LampColor other = alternating(phrase + 1);
        paint(beat.frame, BigRings,
              {ColorBox{.delay = {0.125 * seconds, Spread::Kind::PerLamp},
                        .steps = {{0, color, 1}, {2 * seconds, other, 1}, {4 * seconds, color, 1}, {13 * seconds, color, 0.3, true}}}});
        const Spread degrees{180};
        turn(beat.frame, BigRings,
             {TurnBox{.lamps = every(2, 0),
                      .degrees = degrees,
                      .axis = Axis::Z,
                      .steps = {{0, 0}, {15.5 * seconds, 0, Easing::EaseInOut, TurnDirection::Clockwise, 1}}},
              TurnBox{.lamps = every(2, 1),
                      .degrees = degrees,
                      .axis = Axis::Z,
                      .steps = {{0, 0}, {15.5 * seconds, 180, Easing::EaseInOut, TurnDirection::Counterclockwise, 1}}}});
        move(beat.frame, BigRings, {MoveBox{.distance = {-0.5}, .axis = Axis::Z, .steps = {{.distance = bigRingsNear}}}});
    }

    // A wave through the tiles, row by row.
    void rippleFloor(const Beat& beat) {
        constexpr int rowCount = 7;
        std::vector<MoveBox> rows;
        for (int row = 0; row < rowCount; row++) {
            const double start = row * beat.seconds;
            rows.push_back(MoveBox{.lamps = section(row, rowCount),
                                   .axis = Axis::Y,
                                   .steps = {{start, 0},
                                             {start + 0.5 * beat.seconds, tileRise, Easing::SnapIn},
                                             {start + 0.95 * beat.seconds, 0, Easing::SinkBack}}});
        }
        move(beat.frame, FloorTiles, std::move(rows));
    }

    void switchOff(int songPartEnd) {
        for (int edge : {InnerEdgeLeft, InnerEdgeRight, OuterEdgeLeft, OuterEdgeRight, Chevron}) {
            show.events.push_back(LightEvent{partEnd, edge, lightsOff});
        }
        for (int group : litGroups) {
            show.colors.push_back({partEnd, group, {ColorBox{.steps = {{0, LampColor::White, 0}}}}});
        }
        // Out of sight in the dark.
        const int hidden = (partEnd + songPartEnd) / 2;
        show.moves.push_back({hidden, RingFrames, {MoveBox{.axis = Axis::Z, .steps = {{.distance = ringsAway}}}}});
        show.moves.push_back({hidden, FloorTiles, {MoveBox{.axis = Axis::Y, .steps = {{.distance = 0}}}}});
    }

    static double normalized(double degrees) {
        while (degrees >= 360) {
            degrees -= 360;
        }
        return degrees;
    }

    void turnLaser(int frame, int laser, double degrees, double spread, Easing easing) {
        turn(frame, laser,
             {TurnBox{.degrees = {spread}, .axis = Axis::X, .steps = {{0, degrees, easing}}},
              TurnBox{.axis = Axis::Y, .steps = {{0, laserForward, easing}}}});
    }

    int frameAfter(const Beat& beat, double beatCount) const {
        return beat.frame + static_cast<int>(beatCount * beat.seconds * framesPerSecond);
    }

    void light(int frame, int type, LampColor color, LightEffect effect, double brightness) {
        if (frame < partEnd) {
            show.events.push_back(LightEvent{frame, type, lightValue(basicColor(color), effect), brightness});
        }
    }

    void paint(int frame, int group, std::vector<ColorBox> boxes) {
        add(show.colors, frame, group, std::move(boxes));
    }
    void turn(int frame, int group, std::vector<TurnBox> boxes) {
        add(show.turns, frame, group, std::move(boxes));
    }
    void move(int frame, int group, std::vector<MoveBox> boxes) {
        add(show.moves, frame, group, std::move(boxes));
    }

    // Leaves out what would come after the part's lights are out, delays of the last lamp included.
    template <typename Box>
    void add(std::vector<GroupEvent<Box>>& events, int frame, int group, std::vector<Box> boxes) {
        const double secondsLeft = static_cast<double>(partEnd - frame) / framesPerSecond;
        for (Box& box : boxes) {
            const double delay = longestDelay(box.delay);
            std::erase_if(box.steps, [&](const auto& step) { return step.seconds + delay >= secondsLeft; });
        }
        std::erase_if(boxes, [](const Box& box) { return box.steps.empty(); });
        if (!boxes.empty()) {
            events.push_back({frame, group, std::move(boxes)});
        }
    }

    static double longestDelay(const Spread& delay) {
        // Of the groups with delays per lamp, the big rings have the most.
        constexpr int mostLamps = 15;
        if (delay.kind == Spread::Kind::PerLamp) {
            return delay.amount * mostLamps;
        }
        return delay.amount;
    }

    const SongPlan& plan;
    const std::vector<int>& beats;
    int framesPerSecond;
    GroupLights show;
    bool hasPeakColors = false;
    // Where the lights of the part go out.
    int partEnd = 1;
};

}

GroupLights dragonsShow(const SongPlan& plan, const std::vector<int>& beats, int framesPerSecond) {
    return ShowWriter(plan, beats, framesPerSecond).write();
}

}
