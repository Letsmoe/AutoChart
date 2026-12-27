#pragma once

#include "decoration/affine.hpp"
#include "decoration/corner_color.hpp"

#include "beatsaber-hook/shared/safeptr.hpp"

#include "UnityEngine/Color32.hpp"
#include "UnityEngine/GameObject.hpp"
#include "UnityEngine/Material.hpp"
#include "UnityEngine/Mesh.hpp"
#include "UnityEngine/Transform.hpp"
#include "UnityEngine/Vector2.hpp"
#include "UnityEngine/Vector3.hpp"

#include <span>
#include <vector>

// Meshes whose corners bring their own colours. Main thread only.
namespace autochart {

// An object in the game that shows such a mesh. It is gone with its parent or its scene. Unity's own material
// for flat pictures draws it: it takes the corners' colours and is there without shipping a shader. The game's
// own one shows nothing outside of a menu panel. It paints triangles over each other in their order.
class PaintedMesh {
public:
    // Without a parent the object belongs to the active scene. The counts are how much it has room for at first.
    PaintedMesh(const char* name, UnityEngine::Transform* parent, std::size_t cornerCount, std::size_t indexCount);

    // There may be more of them than before, but not fewer. Triangles need their corners to be there first.
    void setPositions(const std::vector<Triple>& positions);
    void setColors(const std::vector<Color8>& colors);
    void setTexture(UnityEngine::Texture* texture, const std::vector<std::array<float, 2>>& places);
    void setTriangles(const std::vector<std::uint32_t>& indices);
    // For the caller to fill before showTriangles().
    std::span<std::int32_t> triangles();
    void showTriangles();
    void setShown(bool isWanted);
    // Draws it over the menu panel it belongs to and returns its new place in the drawing order.
    int drawOverPanel();
    // The higher the later it is drawn.
    void setQueue(int queue);

    // False once the game has destroyed the object.
    bool isAlive() const;
    UnityEngine::Transform* transform();
    void destroy();

private:
    template <typename Value>
    using Kept = safe_ptr<Array<Value>*>;

    // The game's garbage collector does not see other pointers to them and would free what they point to.
    safe_ptr<UnityEngine::GameObject*> object;
    safe_ptr<UnityEngine::Mesh*> mesh;
    safe_ptr<UnityEngine::Material*> material;
    bool isShown = true;
    // The game copies them; new ones in every frame would make its garbage collector stop the level.
    Kept<UnityEngine::Vector3> positionBuffer;
    Kept<UnityEngine::Color32> colorBuffer;
    Kept<std::int32_t> indexBuffer;
};

}
