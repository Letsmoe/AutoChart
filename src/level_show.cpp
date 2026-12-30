#include "level_show.hpp"

#include "main.hpp"

#include "GlobalNamespace/OVRPlugin.hpp"
#include "UnityEngine/Time.hpp"

#include <chrono>

namespace autochart {
namespace {

constexpr double usualFrameRate = 72;

// Of the player's clock, which goes on at the same speed however fast the song is played.
double secondsNow() {
    return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

double secondsOfAFrame() {
    double rate = GlobalNamespace::OVRPlugin::get_systemDisplayFrequency();
    if (rate <= 0) {
        rate = usualFrameRate;
    }
    logger.info("The headset shows {} frames a second", rate);
    return 1 / rate;
}

}

// The stage is read before it has duplicates, and dimmed with them.
LevelShow::LevelShow(std::unique_ptr<PreparedShow> prepared, GlobalNamespace::ColorScheme* colors, UnityEngine::Transform* parent,
                     Zenject::DiContainer* container)
    : show(std::move(prepared)),
      stage(colors),
      objects(show->scene.show(), show->scene.stageParts(), container),
      instances(PieceInstances::create()),
      drawing({.hasInstances = instances != nullptr}),
      painted("AutoChartShow", nullptr, 0, 0),
      frameSeconds(secondsOfAFrame()),
      layer(parent->get_gameObject()->get_layer()) {
    painted.transform()->SetParent(parent, true);
    if (show->changesBrightness()) {
        dimmer.emplace();
    }
    if (show->changesFog()) {
        fog.emplace();
    }
    logger.info("Showing {} elements in {} copies", show->scene.show().elements.size(), show->scene.copies().size());
}

LevelShow::~LevelShow() {
    painted.destroy();
}

void LevelShow::update(double songSeconds) {
    const double beat = show->tempo.beat(songSeconds);
    stage.look();
    show->scene.update({.beat = beat, .beatsPerMinute = show->tempo.beatsPerMinuteAt(beat)}, stage.lights(), stage.turns());
    show->limit.apply(show->scene, secondsNow());
    changeStage();
    draw(control.update(UnityEngine::Time::get_unscaledDeltaTime(), frameSeconds));
}

void LevelShow::changeStage() {
    const StageMood& mood = show->scene.stageMood();
    objects.apply(show->scene.stageParts());
    if (dimmer) {
        dimmer->setBrightness(mood.brightness * show->limit.stageShare());
    }
    if (fog) {
        fog->apply(mood);
    }
}

void LevelShow::draw(const DrawingDetail& detail) {
    drawing.draw(show->scene, show->limit, detail);
    if (instances) {
        instances->draw(drawing.batches(), detail.mesh, layer);
    }
    const PaintedCopies& copies = drawing.painted();
    painted.setShown(!copies.triangles().empty());
    if (copies.hasNewPositions()) {
        painted.setPositions(copies.positions());
    }
    if (copies.hasNewColors()) {
        painted.setColors(copies.colors());
    }
    if (copies.hasNewTriangles()) {
        painted.setTriangles(copies.triangles());
    }
}

void LevelShow::light(GlobalNamespace::LightWithIdManager* manager) {
    if (dimmer) {
        dimmer->dimLights(manager);
    }
    const float brightness = show->scene.stageMood().brightness * show->limit.stageShare();
    objects.light(show->scene.stageParts(), show->limit.partShares(), brightness, manager);
}

}
