#include "painted_mesh.hpp"

#include "UnityEngine/Bounds.hpp"
#include "UnityEngine/Canvas.hpp"
#include "UnityEngine/MeshFilter.hpp"
#include "UnityEngine/MeshRenderer.hpp"
#include "UnityEngine/Rendering/IndexFormat.hpp"
#include "UnityEngine/Rendering/ShadowCastingMode.hpp"
#include "UnityEngine/Texture2D.hpp"

#include <algorithm>
#include <cstring>

namespace autochart {
namespace {

// Corners change without the mesh telling where it is, so it always counts as visible.
constexpr UnityEngine::Bounds everywhere{{0, 0, 0}, {1000, 1000, 1000}};

// The game takes a picture's alpha for how much it glows, so that is left as it was.
constexpr float redGreenBlue = 14;
// As in Unity's CompareFunction, less or equal.
constexpr float hiddenBehindNearer = 4;

UnityEngine::Material* newMaterial() {
    UnityEngine::Material* material = UnityEngine::Material::New_ctor(UnityEngine::Canvas::GetDefaultCanvasMaterial().ptr());
    material->set_mainTexture(UnityEngine::Texture2D::get_whiteTexture());
    material->SetFloat("_ColorMask", redGreenBlue);
    material->SetFloat("unity_GUIZTestMode", hiddenBehindNearer);
    return material;
}

template <typename Value>
Array<Value>* newArray(std::size_t length) {
    return ArrayW<Value>(length);
}

// The buffer, or a larger one in its place. What was in it is lost.
template <typename Value>
ArrayW<Value> withRoom(safe_ptr<Array<Value>*>& buffer, std::size_t length) {
    if (ArrayW<Value>(buffer.ptr()).size() < length) {
        buffer = newArray<Value>(length + length / 2);
    }
    return ArrayW<Value>(buffer.ptr());
}

template <typename Kind>
void destroyIfAlive(const safe_ptr<Kind*>& object) {
    if (object) {
        UnityEngine::Object::Destroy(object.ptr());
    }
}

}

PaintedMesh::PaintedMesh(const char* name, UnityEngine::Transform* parent, std::size_t cornerCount, std::size_t indexCount)
    : object(UnityEngine::GameObject::New_ctor(name)),
      mesh(UnityEngine::Mesh::New_ctor()),
      material(newMaterial()),
      positionBuffer(newArray<UnityEngine::Vector3>(cornerCount)),
      colorBuffer(newArray<UnityEngine::Color32>(cornerCount)),
      indexBuffer(newArray<std::int32_t>(indexCount)) {
    if (parent) {
        object->get_transform()->SetParent(parent, false);
        object->set_layer(parent->get_gameObject()->get_layer());
    }
    mesh->MarkDynamic();
    mesh->set_indexFormat(UnityEngine::Rendering::IndexFormat::UInt32);
    object->AddComponent<UnityEngine::MeshFilter*>()->set_sharedMesh(mesh.ptr());
    auto* renderer = object->AddComponent<UnityEngine::MeshRenderer*>();
    renderer->set_sharedMaterial(material.ptr());
    renderer->set_shadowCastingMode(UnityEngine::Rendering::ShadowCastingMode::Off);
    renderer->set_receiveShadows(false);
}

void PaintedMesh::setPositions(const std::vector<Triple>& positions) {
    const ArrayW<UnityEngine::Vector3> buffer = withRoom(positionBuffer, positions.size());
    std::ranges::transform(positions, positionBuffer.ptr()->_values,
                           [](const Triple& place) { return UnityEngine::Vector3{place[0], place[1], place[2]}; });
    mesh->SetVertices(buffer, 0, static_cast<int>(positions.size()));
    mesh->set_bounds(everywhere);
}

void PaintedMesh::setColors(const std::vector<Color8>& colors) {
    const ArrayW<UnityEngine::Color32> buffer = withRoom(colorBuffer, colors.size());
    static_assert(sizeof(UnityEngine::Color32) == sizeof(Color8));
    std::memcpy(static_cast<void*>(colorBuffer.ptr()->_values), colors.data(), colors.size() * sizeof(Color8));
    mesh->SetColors(buffer, 0, static_cast<int>(colors.size()));
}

void PaintedMesh::setTriangles(const std::vector<std::uint32_t>& indices) {
    const ArrayW<std::int32_t> buffer = withRoom(indexBuffer, indices.size());
    std::ranges::copy(indices, indexBuffer.ptr()->_values);
    mesh->SetTriangles(buffer, 0, static_cast<int>(indices.size()), 0, false, 0);
}

void PaintedMesh::setTexture(UnityEngine::Texture* texture, const std::vector<std::array<float, 2>>& places) {
    ArrayW<UnityEngine::Vector2> buffer(places.size());
    std::ranges::transform(places, buffer.begin(), [](const auto& place) { return UnityEngine::Vector2{place[0], place[1]}; });
    mesh->set_uv(buffer);
    material->set_mainTexture(texture);
}

std::span<std::int32_t> PaintedMesh::triangles() {
    return ArrayW<std::int32_t>(indexBuffer.ptr()).ref_to();
}

void PaintedMesh::showTriangles() {
    mesh->SetTriangles(ArrayW<std::int32_t>(indexBuffer.ptr()), 0, false);
}

void PaintedMesh::setShown(bool isWanted) {
    if (isWanted == isShown) {
        return;
    }
    isShown = isWanted;
    object->SetActive(isWanted);
}

int PaintedMesh::drawOverPanel() {
    UnityW<UnityEngine::Canvas> canvas = object->GetComponentInParent<UnityEngine::Canvas*>(true);
    if (!canvas) {
        return 0;
    }
    const int order = canvas->get_sortingOrder() + 1;
    object->GetComponent<UnityEngine::MeshRenderer*>()->set_sortingOrder(order);
    return order;
}

void PaintedMesh::setQueue(int queue) {
    material->set_renderQueue(queue);
}

bool PaintedMesh::isAlive() const {
    return static_cast<bool>(object);
}

UnityEngine::Transform* PaintedMesh::transform() {
    return object->get_transform();
}

// Unity keeps meshes and materials until they are destroyed themselves.
void PaintedMesh::destroy() {
    destroyIfAlive(object);
    destroyIfAlive(mesh);
    destroyIfAlive(material);
}

}
