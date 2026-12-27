#pragma once

#include "decoration/saber_glow.hpp"

#include "beatsaber-hook/shared/safeptr.hpp"

#include "GlobalNamespace/SaberModelController.hpp"
#include "UnityEngine/Color.hpp"
#include "UnityEngine/GameObject.hpp"
#include "UnityEngine/Material.hpp"
#include "UnityEngine/Mesh.hpp"
#include "UnityEngine/Transform.hpp"

#include <optional>
#include <string>
#include <vector>

namespace autochart {

// How the glowing edges of the game's saber look, for others to take over.
struct GlowLook {
    // A colour of the material that follows the saber's, and how much of it that takes.
    struct Tint {
        std::string property;
        UnityEngine::Color share;
    };

    UnityW<UnityEngine::Material> material;
    std::vector<Tint> tints;
    int layer = 0;
};

// Null if the game's saber has no such edges.
std::optional<GlowLook> glowOf(GlobalNamespace::SaberModelController* gameSaber);
// The menu has the material without a saber that uses it. Null if it is not there.
std::optional<GlowLook> glowOfMenu();

// Shining parts of a saber. Main thread only.
class GlowModel {
public:
    GlowModel(const GlowShape& shape, const GlowLook& look, UnityEngine::Transform* parent);

    void setColor(const Triple& color);
    void setLayer(int layer);
    // Its place in the drawing order.
    void setOrder(int order);
    void destroy();

private:
    // The game's garbage collector does not see other pointers to them and would free what they point to.
    safe_ptr<UnityEngine::GameObject*> object;
    safe_ptr<UnityEngine::Mesh*> mesh;
    std::vector<GlowLook::Tint> tints;
};

}
