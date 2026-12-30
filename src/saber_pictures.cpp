#include "saber_pictures.hpp"

#include "saber_library.hpp"
#include "saber_model.hpp"

#include "bsml/shared/BSML/MainThreadScheduler.hpp"

#include "UnityEngine/Camera.hpp"
#include "UnityEngine/CameraClearFlags.hpp"
#include "UnityEngine/Color.hpp"
#include "UnityEngine/HideFlags.hpp"
#include "UnityEngine/Quaternion.hpp"
#include "UnityEngine/Rect.hpp"
#include "UnityEngine/RenderTexture.hpp"
#include "UnityEngine/Texture2D.hpp"
#include "UnityEngine/TextureFormat.hpp"
#include "UnityEngine/Vector2.hpp"

#include <algorithm>

namespace autochart {
namespace {

constexpr int pictureSide = 128;
constexpr float pauseSeconds = 0.05f;

// Far below the menu, where nothing else is.
constexpr UnityEngine::Vector3 studio{0, -300, 0};
constexpr UnityEngine::Color background{0.05f, 0.06f, 0.1f, 1};
constexpr Triple left{1, 0.18f, 0.49f};
constexpr Triple right{0.18f, 0.84f, 1};

// The handle and the lower blade, in metres: a whole saber would be a thin line.
constexpr float middleOfPicture = 0.14f;
constexpr float halfHeight = 0.27f;
constexpr float eyeDistance = 1;
// Degrees between the blade and the picture's lower edge.
constexpr float slope = 45;

std::string keyOf(const SaberChoice& choice) {
    return std::to_string(static_cast<int>(choice.source)) + choice.id;
}

bool hasModel(const SaberChoice& choice) {
    return choice.source == SaberSource::Own || SaberLibrary::instance().mesh(choice).has_value();
}

UnityEngine::Camera* newCamera(UnityEngine::Transform* saber) {
    auto* object = UnityEngine::GameObject::New_ctor("AutoChartSaberCamera");
    object->get_transform()->SetParent(saber, false);
    object->get_transform()->set_localPosition({eyeDistance, 0, middleOfPicture});
    object->get_transform()->set_localRotation(
        UnityEngine::Quaternion::op_Multiply(UnityEngine::Quaternion::Euler(0, -90, 0), UnityEngine::Quaternion::Euler(0, 0, -slope)));
    auto* camera = object->AddComponent<UnityEngine::Camera*>();
    camera->set_enabled(false);
    camera->set_clearFlags(UnityEngine::CameraClearFlags::SolidColor);
    camera->set_backgroundColor(background);
    camera->set_orthographic(true);
    camera->set_orthographicSize(halfHeight);
    camera->set_nearClipPlane(0.01f);
    camera->set_farClipPlane(2 * eyeDistance);
    return camera;
}

UnityEngine::Texture2D* photograph(UnityEngine::Camera* camera) {
    auto* target = UnityEngine::RenderTexture::New_ctor(pictureSide, pictureSide, 24);
    camera->set_targetTexture(target);
    camera->Render();
    UnityW<UnityEngine::RenderTexture> before = UnityEngine::RenderTexture::get_active();
    UnityEngine::RenderTexture::set_active(target);
    // Without alpha, which the sabers use for their glow.
    auto* picture = UnityEngine::Texture2D::New_ctor(pictureSide, pictureSide, UnityEngine::TextureFormat::RGB24, false);
    picture->ReadPixels(UnityEngine::Rect{0, 0, pictureSide, pictureSide}, 0, 0);
    picture->Apply();
    UnityEngine::RenderTexture::set_active(before);
    camera->set_targetTexture(nullptr);
    UnityEngine::Object::Destroy(target);
    return picture;
}

UnityEngine::Sprite* takePicture(const SaberMesh& mesh) {
    auto* holder = UnityEngine::GameObject::New_ctor("AutoChartSaberStudio");
    holder->get_transform()->set_position(studio);
    SaberModel model(mesh, holder->get_transform(), glowOfMenu());
    model.setColors(right, left);
    model.sortFrom({eyeDistance, 0, middleOfPicture});
    UnityEngine::Texture2D* picture = photograph(newCamera(holder->get_transform()));
    model.destroy();
    UnityEngine::Object::Destroy(holder);

    picture->set_hideFlags(UnityEngine::HideFlags::DontUnloadUnusedAsset);
    UnityW<UnityEngine::Sprite> sprite =
        UnityEngine::Sprite::Create(picture, UnityEngine::Rect{0, 0, pictureSide, pictureSide}, UnityEngine::Vector2{0.5f, 0.5f});
    sprite->set_hideFlags(UnityEngine::HideFlags::DontUnloadUnusedAsset);
    return sprite;
}

}

SaberPictures& SaberPictures::instance() {
    static SaberPictures pictures;
    return pictures;
}

UnityEngine::Sprite* SaberPictures::picture(const SaberChoice& choice) {
    const auto known = taken.find(keyOf(choice));
    if (known != taken.end()) {
        return known->second.ptr();
    }
    if (std::ranges::contains(wanted, choice) || !hasModel(choice)) {
        return nullptr;
    }
    wanted.push_back(choice);
    if (wanted.size() == 1) {
        BSML::MainThreadScheduler::ScheduleAfterTime(pauseSeconds, [this] { takeNext(); });
    }
    return nullptr;
}

void SaberPictures::takeNext() {
    const SaberChoice choice = wanted.front();
    if (const std::optional<SaberMesh> mesh = SaberLibrary::instance().mesh(choice)) {
        taken[keyOf(choice)] = takePicture(*mesh);
    }
    wanted.erase(wanted.begin());
    if (!wanted.empty()) {
        BSML::MainThreadScheduler::ScheduleAfterTime(pauseSeconds, [this] { takeNext(); });
        return;
    }
    if (onTaken) {
        onTaken();
    }
}

}
