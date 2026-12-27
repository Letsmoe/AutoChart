#pragma once

#include "decoration/detail_control.hpp"
#include "decoration/tempo_map.hpp"
#include "painted_mesh.hpp"
#include "piece_instances.hpp"
#include "stage_dimmer.hpp"
#include "stage_fog.hpp"
#include "stage_objects.hpp"
#include "stage_reader.hpp"

#include <filesystem>
#include <memory>

namespace autochart {

// A show that is ready to be played.
struct PreparedShow {
    ShowScene scene;
    FlashLimit limit;
    TempoMap tempo;
};

struct ShowRequest {
    std::filesystem::path levelFolder;
    // As the level's Info.dat names them.
    std::string characteristic;
    std::string difficulty;
    double beatsPerMinute = 120;
    // For players who want fewer effects.
    bool isCalm = false;
};

// Reads the show of a difficulty; null if it has none. Works on any thread. Throws UserError.
std::unique_ptr<PreparedShow> prepareShow(const ShowRequest& request);

// Shows it on the stage of the running level. Main thread only.
class LevelShow {
public:
    // The stage has to be loaded and started. What is drawn is gone with the level that parent belongs to.
    LevelShow(std::unique_ptr<PreparedShow> show, GlobalNamespace::ColorScheme* colors, UnityEngine::Transform* parent,
              Zenject::DiContainer* container);
    ~LevelShow();
    LevelShow(const LevelShow&) = delete;
    LevelShow& operator=(const LevelShow&) = delete;

    // In every frame.
    void update(double songSeconds);
    // Before the manager tells that its lights have changed.
    void light(GlobalNamespace::LightWithIdManager* manager);
    // After the game has moved its rings or a box.
    void followRings() {
        objects.followRings();
    }
    void followBox(GlobalNamespace::ParametricBoxController* box) {
        objects.followBox(box);
    }

    // False once the level is gone.
    bool isAlive() const {
        return painted.isAlive();
    }

private:
    void draw(const DrawingDetail& detail);
    void changeStage();

    std::unique_ptr<PreparedShow> show;
    StageReader stage;
    StageObjects objects;
    // Both only if the show changes them.
    std::optional<StageDimmer> dimmer;
    std::optional<StageFog> fog;
    // Null if the game cannot draw instances.
    std::unique_ptr<PieceInstances> instances;
    ShowDrawing drawing;
    PaintedMesh painted;
    DetailControl control;
    // What a frame may take.
    double frameSeconds;
    int layer;
};

}
