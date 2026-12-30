#pragma once

#include "decoration/saber_drawing.hpp"
#include "glow_model.hpp"
#include "painted_mesh.hpp"

#include "UnityEngine/Texture2D.hpp"

namespace autochart {

// One of AutoChart's sabers in the game. Main thread only.
class SaberModel {
public:
    // Points along the parent's z. Without a look of the game to take over, what shines is painted as well.
    SaberModel(const SaberMesh& mesh, UnityEngine::Transform* parent, const std::optional<GlowLook>& look);

    // Its own colour, and that of the other hand.
    void setColors(const Triple& own, const Triple& other);
    // The same, but see-through: 0 is invisible. Without parts that shine like the game's.
    void setFaintColors(const Triple& own, const Triple& other, float opacity);
    // To be called in every frame, because the order of the triangles depends on where the player looks from.
    void follow();
    // The eye is in the saber's own space.
    void sortFrom(const Triple& eye);
    // The game's cameras show some layers only.
    void setLayer(int layer);
    void drawOverPanel();
    void setShown(bool isWanted) {
        painted.setShown(isWanted);
    }

    bool isAlive() const {
        return painted.isAlive();
    }
    UnityEngine::Transform* transform() {
        return painted.transform();
    }
    void destroy();

private:
    struct Glow {
        GlowModel model;
        // In the colour of this hand, else in that of the other one.
        bool isOwn;
    };

    // Holds all textures of a saber, because it is drawn with one material.
    struct Picture {
        safe_ptr<UnityEngine::Texture2D*> texture;
        std::vector<TextureArea> areas;
    };

    SaberModel(const SaberMesh& mesh, const Picture& picture, UnityEngine::Transform* parent);
    static Picture combinedPicture(const SaberMesh& mesh);
    void addGlow(const GlowShape& shape, const GlowLook& look, bool isOwn);

    SaberDrawing drawing;
    PaintedMesh painted;
    std::vector<Glow> glows;
    // Null for sabers without pictures.
    safe_ptr<UnityEngine::Texture2D*> texture;
};

}
