#include "saber_model.hpp"

#include "main.hpp"

#include "UnityEngine/Camera.hpp"
#include "UnityEngine/ImageConversion.hpp"
#include "UnityEngine/Rect.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace autochart {
namespace {

constexpr int maxPictureSide = 2048;
constexpr int picturePadding = 4;
constexpr int afterGlowQueue = 3014;
constexpr Triple behindTheHand{0, 0.3f, -0.4f};

SaberMesh paintedPart(const SaberMesh& mesh, const std::optional<GlowLook>& look) {
    if (look) {
        return withoutGlow(mesh);
    }
    return mesh;
}

UnityEngine::Texture2D* pictureOf(const std::vector<unsigned char>& png) {
    ArrayW<std::uint8_t> bytes(png.size());
    std::memcpy(bytes.begin(), png.data(), png.size());
    UnityEngine::Texture2D* picture = UnityEngine::Texture2D::New_ctor(2, 2);
    if (!UnityEngine::ImageConversion::LoadImage(picture, bytes)) {
        logger.error("A texture of a saber cannot be read");
    }
    return picture;
}

}

SaberModel::Picture SaberModel::combinedPicture(const SaberMesh& mesh) {
    if (mesh.textures.empty()) {
        return {.texture = {}, .areas = {TextureArea{}}};
    }
    ArrayW<UnityEngine::Texture2D*> pictures(mesh.textures.size() + 1);
    std::ranges::transform(mesh.textures, pictures.begin(), pictureOf);
    pictures[mesh.textures.size()] = UnityEngine::Texture2D::New_ctor(8, 8);
    UnityEngine::Texture2D* white = pictures[mesh.textures.size()];
    ArrayW<UnityEngine::Color32> pixels(64);
    std::memset(static_cast<void*>(pixels.begin()), 255, 64 * sizeof(UnityEngine::Color32));
    white->SetPixels32(pixels);
    white->Apply();

    Picture combined{.texture = UnityEngine::Texture2D::New_ctor(2, 2), .areas = {}};
    for (const UnityEngine::Rect& area : combined.texture->PackTextures(pictures, picturePadding, maxPictureSide)) {
        combined.areas.push_back({.x = area.m_XMin, .y = area.m_YMin, .width = area.m_Width, .height = area.m_Height});
    }
    for (UnityEngine::Texture2D* picture : pictures) {
        UnityEngine::Object::Destroy(picture);
    }
    // The middle of the white spot, so that no neighbour shines through its edge.
    TextureArea& spot = combined.areas.back();
    spot = {.x = spot.x + spot.width / 2, .y = spot.y + spot.height / 2, .width = 0, .height = 0};
    return combined;
}

SaberModel::SaberModel(const SaberMesh& mesh, UnityEngine::Transform* parent, const std::optional<GlowLook>& look)
    : SaberModel(paintedPart(mesh, look), combinedPicture(mesh), parent) {
    if (!look) {
        return;
    }
    addGlow(glowShape(mesh, SaberRole::Glow), *look, true);
    addGlow(glowShape(mesh, SaberRole::Other), *look, false);
}

SaberModel::SaberModel(const SaberMesh& mesh, const Picture& picture, UnityEngine::Transform* parent)
    : drawing(mesh, picture.areas),
      painted("AutoChartSaber", parent, drawing.positions().size(), drawing.indexCount()),
      texture(picture.texture) {
    painted.setPositions(drawing.positions());
    if (texture) {
        painted.setTexture(texture.ptr(), drawing.texturePlaces());
    }
    sortFrom(behindTheHand);
    // After the glow, which hides what is behind it.
    painted.setQueue(afterGlowQueue);
}

void SaberModel::addGlow(const GlowShape& shape, const GlowLook& look, bool isOwn) {
    if (!shape.positions.empty()) {
        glows.push_back({.model = GlowModel(shape, look, transform()), .isOwn = isOwn});
    }
}

void SaberModel::setColors(const Triple& own, const Triple& other) {
    painted.setColors(drawing.colors(own, other));
    for (Glow& glow : glows) {
        if (glow.isOwn) {
            glow.model.setColor(own);
        } else {
            glow.model.setColor(other);
        }
    }
}

void SaberModel::setFaintColors(const Triple& own, const Triple& other, float opacity) {
    std::vector<Color8> colors = drawing.colors(own, other);
    for (Color8& color : colors) {
        color.alpha = static_cast<std::uint8_t>(std::lround(opacity * 255));
    }
    painted.setColors(colors);
}

void SaberModel::setLayer(int layer) {
    transform()->get_gameObject()->set_layer(layer);
    for (Glow& glow : glows) {
        glow.model.setLayer(layer);
    }
}

void SaberModel::drawOverPanel() {
    const int order = painted.drawOverPanel();
    for (Glow& glow : glows) {
        glow.model.setOrder(order);
    }
}

void SaberModel::follow() {
    UnityEngine::Camera* camera = UnityEngine::Camera::get_main();
    if (!camera) {
        return;
    }
    const UnityEngine::Vector3 eye = transform()->InverseTransformPoint(camera->get_transform()->get_position());
    sortFrom({eye.x, eye.y, eye.z});
}

void SaberModel::sortFrom(const Triple& eye) {
    drawing.sortTriangles(eye, painted.triangles());
    painted.showTriangles();
}

void SaberModel::destroy() {
    for (Glow& glow : glows) {
        glow.model.destroy();
    }
    painted.destroy();
    if (texture) {
        UnityEngine::Object::Destroy(texture.ptr());
    }
}

}
