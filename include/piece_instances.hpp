#pragma once

#include "decoration/show_drawing.hpp"

#include "beatsaber-hook/shared/safeptr.hpp"

#include "UnityEngine/Material.hpp"
#include "UnityEngine/MaterialPropertyBlock.hpp"
#include "UnityEngine/Matrix4x4.hpp"
#include "UnityEngine/Mesh.hpp"
#include "UnityEngine/Vector4.hpp"

#include <memory>

namespace autochart {

// Draws many pieces that differ in place and colour with one call, with the shaders of the game's own lights.
// Main thread only.
class PieceInstances {
public:
    // Null if this game cannot: its shaders may have been built without that ability, which only drawing shows.
    static std::unique_ptr<PieceInstances> create();
    ~PieceInstances();
    PieceInstances(const PieceInstances&) = delete;
    PieceInstances& operator=(const PieceInstances&) = delete;

    // For the frame that is being made, on a layer of the game.
    void draw(std::span<const InstanceBatch> batches, MeshDetail detail, int layer);

private:
    using Material = safe_ptr<UnityEngine::Material*>;
    using Mesh = safe_ptr<UnityEngine::Mesh*>;

    PieceInstances(UnityEngine::Shader* light, UnityEngine::Shader* opaque);

    bool canDraw() const;
    bool canDraw(const Material& material) const;
    const Mesh& meshOf(std::size_t kind, MeshDetail detail);
    void drawPart(const InstanceBatch& batch, std::size_t first, std::size_t count, UnityEngine::Mesh* mesh, int layer);
    void fill(const InstanceBatch& batch, std::size_t first, std::size_t count) const;

    // By InstanceMaterial.
    std::array<Material, 2> materials;
    // By detail and kind, made when they are needed.
    std::array<std::array<std::optional<Mesh>, pieceKindCount>, 2> meshes;
    int colorProperty;
    // The game copies them; new ones in every frame would make its garbage collector stop the level.
    safe_ptr<UnityEngine::MaterialPropertyBlock*> block;
    safe_ptr<Array<UnityEngine::Matrix4x4>*> matrices;
    safe_ptr<Array<UnityEngine::Vector4>*> colors;
};

}
