#include "glow_model.hpp"

#include "main.hpp"

#include "GlobalNamespace/SetSaberGlowColor.hpp"
#include "UnityEngine/MaterialPropertyBlock.hpp"
#include "UnityEngine/MeshFilter.hpp"
#include "UnityEngine/MeshRenderer.hpp"
#include "UnityEngine/Rendering/IndexFormat.hpp"
#include "UnityEngine/Rendering/ShadowCastingMode.hpp"
#include "UnityEngine/Resources.hpp"
#include "UnityEngine/Vector2.hpp"
#include "UnityEngine/Vector3.hpp"

#include <algorithm>
#include <numeric>
#include <string_view>

namespace autochart {
namespace {

constexpr std::string_view glowingEdgesName = "SaberGlowingEdges";
constexpr std::string_view glowMaterialName = "GlowSaberInstancedLW";
constexpr const char* usualColorProperty = "_Color";

ArrayW<UnityEngine::Vector3> vectorsOf(const std::vector<Triple>& places) {
    ArrayW<UnityEngine::Vector3> vectors(places.size());
    std::ranges::transform(places, vectors.begin(), [](const Triple& place) { return UnityEngine::Vector3{place[0], place[1], place[2]}; });
    return vectors;
}

UnityEngine::Mesh* meshOf(const GlowShape& shape) {
    const std::size_t count = shape.positions.size();
    ArrayW<int> triangles(count);
    std::iota(triangles.begin(), triangles.end(), 0);
    // The material reads both; these values leave it as it is.
    ArrayW<UnityEngine::Vector2> texturePlaces(count);
    std::ranges::fill(texturePlaces, UnityEngine::Vector2{0.5f, 0.5f});
    ArrayW<UnityEngine::Color> colors(count);
    std::ranges::fill(colors, UnityEngine::Color{1, 1, 1, 1});

    UnityEngine::Mesh* mesh = UnityEngine::Mesh::New_ctor();
    mesh->set_indexFormat(UnityEngine::Rendering::IndexFormat::UInt32);
    mesh->set_vertices(vectorsOf(shape.positions));
    mesh->set_normals(vectorsOf(shape.normals));
    mesh->set_uv(texturePlaces);
    mesh->set_colors(colors);
    mesh->set_triangles(triangles);
    mesh->RecalculateBounds();
    return mesh;
}

std::vector<GlowLook::Tint> usualTints(UnityEngine::Material* material) {
    float strength = 1;
    if (material->HasProperty(usualColorProperty)) {
        strength = material->GetColor(usualColorProperty).a;
    }
    return {{.property = usualColorProperty, .share = {1, 1, 1, strength}}};
}

// What the game does to these edges to give them the colour of the hand.
std::vector<GlowLook::Tint> tintsOf(GlobalNamespace::SaberModelController* gameSaber, UnityEngine::MeshRenderer* edges) {
    for (auto* source : gameSaber->GetComponentsInChildren<GlobalNamespace::SetSaberGlowColor*>(true)) {
        if (source->_meshRenderer.unsafe_ptr() != edges || !source->_propertyTintColorPairs) {
            continue;
        }
        std::vector<GlowLook::Tint> tints;
        for (auto* pair : source->_propertyTintColorPairs) {
            tints.push_back({.property = static_cast<std::string>(pair->property), .share = pair->tintColor});
        }
        return tints;
    }
    return usualTints(edges->get_sharedMaterial());
}

}

std::optional<GlowLook> glowOf(GlobalNamespace::SaberModelController* gameSaber) {
    for (UnityEngine::MeshRenderer* renderer : gameSaber->GetComponentsInChildren<UnityEngine::MeshRenderer*>(true)) {
        if (static_cast<std::string>(renderer->get_name()) == glowingEdgesName) {
            return GlowLook{.material = renderer->get_sharedMaterial(),
                            .tints = tintsOf(gameSaber, renderer),
                            .layer = renderer->get_gameObject()->get_layer()};
        }
    }
    logger.warn("The game's saber has no glowing edges");
    return std::nullopt;
}

std::optional<GlowLook> glowOfMenu() {
    for (UnityEngine::Material* material : UnityEngine::Resources::FindObjectsOfTypeAll<UnityEngine::Material*>()) {
        if (static_cast<std::string>(material->get_name()) == glowMaterialName) {
            return GlowLook{.material = material, .tints = usualTints(material)};
        }
    }
    logger.warn("The menu has no material for glowing sabers");
    return std::nullopt;
}

GlowModel::GlowModel(const GlowShape& shape, const GlowLook& look, UnityEngine::Transform* parent)
    : object(UnityEngine::GameObject::New_ctor("AutoChartSaberGlow")), mesh(meshOf(shape)), tints(look.tints) {
    object->get_transform()->SetParent(parent, false);
    setLayer(parent->get_gameObject()->get_layer());
    object->AddComponent<UnityEngine::MeshFilter*>()->set_sharedMesh(mesh.ptr());
    auto* renderer = object->AddComponent<UnityEngine::MeshRenderer*>();
    UnityW<UnityEngine::Material> material = look.material;
    renderer->set_sharedMaterial(material);
    renderer->set_shadowCastingMode(UnityEngine::Rendering::ShadowCastingMode::Off);
    renderer->set_receiveShadows(false);
}

void GlowModel::setColor(const Triple& color) {
    auto* block = UnityEngine::MaterialPropertyBlock::New_ctor();
    for (const auto& [property, share] : tints) {
        block->SetColor(property, UnityEngine::Color{color[0] * share.r, color[1] * share.g, color[2] * share.b, share.a});
    }
    object->GetComponent<UnityEngine::MeshRenderer*>()->SetPropertyBlock(block);
}

void GlowModel::setLayer(int layer) {
    object->set_layer(layer);
}

void GlowModel::setOrder(int order) {
    object->GetComponent<UnityEngine::MeshRenderer*>()->set_sortingOrder(order);
}

void GlowModel::destroy() {
    if (object) {
        UnityEngine::Object::Destroy(object.ptr());
    }
    if (mesh) {
        UnityEngine::Object::Destroy(mesh.ptr());
    }
}

}
