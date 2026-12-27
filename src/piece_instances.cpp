#include "piece_instances.hpp"

#include "main.hpp"

#include "UnityEngine/Color.hpp"
#include "UnityEngine/Color32.hpp"
#include "UnityEngine/Graphics.hpp"
#include "UnityEngine/HideFlags.hpp"
#include "UnityEngine/Object.hpp"
#include "UnityEngine/Rect.hpp"
#include "UnityEngine/RenderTexture.hpp"
#include "UnityEngine/Rendering/CommandBuffer.hpp"
#include "UnityEngine/Rendering/RenderTargetIdentifier.hpp"
#include "UnityEngine/Rendering/ShadowCastingMode.hpp"
#include "UnityEngine/Resources.hpp"
#include "UnityEngine/Shader.hpp"
#include "UnityEngine/Texture2D.hpp"
#include "UnityEngine/Vector3.hpp"

#include <algorithm>
#include <cstring>
#include <ranges>

namespace autochart {
namespace {

// The game takes no more at once.
constexpr std::size_t mostInOneCall = 1023;
constexpr int testSize = 8;

UnityEngine::Shader* shaderNamed(std::string_view name) {
    for (UnityEngine::Shader* shader : UnityEngine::Resources::FindObjectsOfTypeAll<UnityEngine::Shader*>()) {
        if (static_cast<std::string>(shader->get_name()) == name) {
            return shader;
        }
    }
    return nullptr;
}

// Nothing in the game refers to these, so it would clear them away.
template <typename Object>
Object* kept(Object* object) {
    object->set_hideFlags(UnityEngine::HideFlags::DontUnloadUnusedAsset);
    return object;
}

UnityEngine::Material* newMaterial(UnityEngine::Shader* shader) {
    UnityEngine::Material* material = kept(UnityEngine::Material::New_ctor(shader));
    material->set_enableInstancing(true);
    return material;
}

UnityEngine::Mesh* newMesh(const ShapePart& part) {
    ArrayW<UnityEngine::Vector3> places(part.corners.size());
    ArrayW<UnityEngine::Vector3> normals(part.corners.size());
    for (std::size_t index = 0; index < part.corners.size(); index++) {
        const auto& [position, normal, phase, paint, unused] = part.corners[index];
        // The game's z points the other way.
        places[index] = {position[0], position[1], -position[2]};
        normals[index] = {static_cast<float>(normal[0]) / 127, static_cast<float>(normal[1]) / 127, -static_cast<float>(normal[2]) / 127};
    }
    ArrayW<std::int32_t> indices(part.indices.size());
    std::ranges::copy(part.indices, indices.begin());
    UnityEngine::Mesh* mesh = kept(UnityEngine::Mesh::New_ctor());
    mesh->SetVertices(places);
    mesh->SetNormals(normals);
    mesh->SetTriangles(indices, 0);
    return mesh;
}

template <typename Object>
void destroyIfAlive(const safe_ptr<Object*>& object) {
    if (object) {
        UnityEngine::Object::Destroy(object.ptr());
    }
}

// A picture that is red on its left half and blue on the other one.
InstanceBatch testBatch() {
    InstanceBatch batch{.kind = kindNamed("plate"), .material = InstanceMaterial::Light, .matrices = {}, .colors = {}};
    for (const float side : {-0.5f, 0.5f}) {
        batch.matrices.push_back({1, 0, 0, 0, 0, 2, 0, 0, 0, 0, 1, 0, side, 0, -5, 1});
        batch.colors.push_back({0.5f - side, 0, 0.5f + side, 1});
    }
    return batch;
}

bool isRedThenBlue(UnityEngine::RenderTexture* picture) {
    UnityW<UnityEngine::RenderTexture> before = UnityEngine::RenderTexture::get_active();
    UnityEngine::RenderTexture::set_active(picture);
    UnityEngine::Texture2D* copy = UnityEngine::Texture2D::New_ctor(testSize, testSize);
    copy->ReadPixels(UnityEngine::Rect(0, 0, testSize, testSize), 0, 0);
    UnityEngine::RenderTexture::set_active(before);
    const UnityEngine::Color left = copy->GetPixel(testSize / 4, testSize / 2);
    const UnityEngine::Color right = copy->GetPixel(testSize * 3 / 4, testSize / 2);
    UnityEngine::Object::Destroy(copy);
    logger.info("Trying instances: {:.2f} {:.2f} {:.2f} and {:.2f} {:.2f} {:.2f}", left.r, left.g, left.b, right.r, right.g, right.b);
    constexpr float leastDifference = 0.1f;
    return left.r - left.b > leastDifference && right.b - right.r > leastDifference;
}

}

std::unique_ptr<PieceInstances> PieceInstances::create() {
    // What the game can do does not change while it runs.
    static std::optional<bool> isKnownToWork;
    if (isKnownToWork == false) {
        return nullptr;
    }
    UnityEngine::Shader* light = shaderNamed("Custom/TransparentNeonLight");
    UnityEngine::Shader* opaque = shaderNamed("Custom/OpaqueNeonLight");
    if (!light || !opaque) {
        logger.warn("This stage has no shaders for instances");
        return nullptr;
    }
    std::unique_ptr<PieceInstances> instances(new PieceInstances(light, opaque));
    if (!isKnownToWork) {
        isKnownToWork = instances->canDraw();
        logger.info("Pieces are drawn as instances: {}", *isKnownToWork);
    }
    if (!*isKnownToWork) {
        return nullptr;
    }
    return instances;
}

PieceInstances::PieceInstances(UnityEngine::Shader* light, UnityEngine::Shader* opaque)
    : materials{newMaterial(light), newMaterial(opaque)},
      colorProperty(UnityEngine::Shader::PropertyToID("_Color")),
      block(UnityEngine::MaterialPropertyBlock::New_ctor()),
      matrices(static_cast<Array<UnityEngine::Matrix4x4>*>(ArrayW<UnityEngine::Matrix4x4>(mostInOneCall))),
      colors(static_cast<Array<UnityEngine::Vector4>*>(ArrayW<UnityEngine::Vector4>(mostInOneCall))) {
    materials[static_cast<std::size_t>(InstanceMaterial::Light)]->EnableKeyword("MULTIPLY_COLOR_WITH_ALPHA");
}

PieceInstances::~PieceInstances() {
    std::ranges::for_each(materials, destroyIfAlive<UnityEngine::Material>);
    for (const std::optional<Mesh>& mesh : meshes | std::views::join) {
        if (mesh) {
            destroyIfAlive(*mesh);
        }
    }
}

bool PieceInstances::canDraw() const {
    return std::ranges::all_of(materials, [this](const Material& material) { return canDraw(material); });
}

// The game draws all instances alike, or none, if a shader does not know them.
bool PieceInstances::canDraw(const Material& material) const {
    UnityEngine::RenderTexture* picture = UnityEngine::RenderTexture::GetTemporary(testSize, testSize, 16);
    const InstanceBatch batch = testBatch();
    const Mesh plate(newMesh(plainPiece(batch.kind)));
    fill(batch, 0, batch.matrices.size());
    auto* commands = UnityEngine::Rendering::CommandBuffer::New_ctor();
    commands->SetRenderTarget(
        UnityEngine::Rendering::RenderTargetIdentifier::op_Implicit___UnityEngine__Rendering__RenderTargetIdentifier(picture));
    commands->ClearRenderTarget(true, true, UnityEngine::Color{0, 0, 0, 0});
    commands->SetViewProjectionMatrices(UnityEngine::Matrix4x4::get_identity(), UnityEngine::Matrix4x4::Ortho(-1, 1, -1, 1, 0.1f, 10));
    commands->DrawMeshInstanced(plate.ptr(), 0, material.ptr(), 0, ArrayW<UnityEngine::Matrix4x4>(matrices.ptr()),
                                static_cast<int>(batch.matrices.size()), block.ptr());
    UnityEngine::Graphics::ExecuteCommandBuffer(commands);
    commands->Release();
    const bool isRight = isRedThenBlue(picture);
    UnityEngine::RenderTexture::ReleaseTemporary(picture);
    destroyIfAlive(plate);
    return isRight;
}

const PieceInstances::Mesh& PieceInstances::meshOf(std::size_t kind, MeshDetail detail) {
    std::optional<Mesh>& mesh = meshes.at(static_cast<std::size_t>(detail)).at(kind);
    if (!mesh) {
        mesh.emplace(newMesh(plainPiece(kind, detail)));
    }
    return *mesh;
}

void PieceInstances::draw(std::span<const InstanceBatch> batches, MeshDetail detail, int layer) {
    for (const InstanceBatch& batch : batches) {
        for (std::size_t first = 0; first < batch.matrices.size(); first += mostInOneCall) {
            const std::size_t count = std::min(mostInOneCall, batch.matrices.size() - first);
            drawPart(batch, first, count, meshOf(batch.kind, detail).ptr(), layer);
        }
    }
}

void PieceInstances::drawPart(const InstanceBatch& batch, std::size_t first, std::size_t count, UnityEngine::Mesh* mesh, int layer) {
    fill(batch, first, count);
    UnityEngine::Graphics::DrawMeshInstanced(mesh, 0, materials.at(static_cast<std::size_t>(batch.material)).ptr(),
                                             ArrayW<UnityEngine::Matrix4x4>(matrices.ptr()), static_cast<int>(count), block.ptr(),
                                             UnityEngine::Rendering::ShadowCastingMode::Off, false, layer);
}

void PieceInstances::fill(const InstanceBatch& batch, std::size_t first, std::size_t count) const {
    static_assert(sizeof(UnityEngine::Matrix4x4) == sizeof(InstanceMatrix) && sizeof(UnityEngine::Vector4) == sizeof(InstanceColor));
    std::memcpy(static_cast<void*>(matrices.ptr()->_values), &batch.matrices[first], count * sizeof(InstanceMatrix));
    std::memcpy(static_cast<void*>(colors.ptr()->_values), &batch.colors[first], count * sizeof(InstanceColor));
    // The size of a list is settled when it is set for the first time, so it is always the whole one.
    block.ptr()->SetVectorArray(colorProperty, ArrayW<UnityEngine::Vector4>(colors.ptr()));
}

}
