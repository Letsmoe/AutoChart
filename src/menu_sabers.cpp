#include "menu_sabers.hpp"

#include "main.hpp"
#include "saber_library.hpp"
#include "saber_model.hpp"

#include "bsml/shared/BSML/MainThreadScheduler.hpp"

#include "GlobalNamespace/MenuPlayerController.hpp"
#include "GlobalNamespace/VRController.hpp"
#include "UnityEngine/Material.hpp"
#include "UnityEngine/Renderer.hpp"
#include "UnityEngine/Resources.hpp"
#include "UnityEngine/Shader.hpp"

#include <memory>
#include <string>
#include <vector>

namespace autochart {
namespace {

struct HeldPair {
    SaberChoice choice;
    SaberModel left;
    SaberModel right;
    // The game's handles, to be shown again without a saber.
    std::vector<safe_ptr<UnityEngine::Renderer*>> hidden;
};

std::unique_ptr<HeldPair> heldPair;

// Null while the menu is not there.
GlobalNamespace::MenuPlayerController* findPlayer() {
    for (GlobalNamespace::MenuPlayerController* player :
         UnityEngine::Resources::FindObjectsOfTypeAll<GlobalNamespace::MenuPlayerController*>()) {
        if (player->get_leftController() && player->get_rightController() && player->get_gameObject()->get_activeInHierarchy()) {
            return player;
        }
    }
    return nullptr;
}

// The pointer and its cursor move from hand to hand below the same controllers.
bool isPointer(UnityEngine::Renderer* renderer) {
    const std::string name = static_cast<std::string>(renderer->get_name());
    UnityW<UnityEngine::Material> material = renderer->get_sharedMaterial();
    if (name.contains("Pointer") || name.contains("Cursor") || !material) {
        return true;
    }
    return static_cast<std::string>(material->get_shader()->get_name()).contains("Pointer");
}

void hideHandle(GlobalNamespace::VRController* controller, std::vector<safe_ptr<UnityEngine::Renderer*>>& hidden) {
    for (UnityEngine::Renderer* renderer : controller->GetComponentsInChildren<UnityEngine::Renderer*>(true)) {
        if (!renderer->get_enabled() || isPointer(renderer)) {
            continue;
        }
        logger.info("Hiding {} of the menu's controller", static_cast<std::string>(renderer->get_name()));
        renderer->set_enabled(false);
        hidden.emplace_back(renderer);
    }
}

UnityEngine::Transform* handOf(GlobalNamespace::VRController* controller) {
    if (UnityW<UnityEngine::Transform> anchor = controller->get_viewAnchorTransform()) {
        return anchor;
    }
    return controller->get_transform();
}

void releasePair() {
    if (!heldPair) {
        return;
    }
    heldPair->left.destroy();
    heldPair->right.destroy();
    for (safe_ptr<UnityEngine::Renderer*>& renderer : heldPair->hidden) {
        if (renderer) {
            renderer->set_enabled(true);
        }
    }
    heldPair.reset();
}

bool isHeld() {
    return heldPair && heldPair->left.isAlive() && heldPair->right.isAlive();
}

// Runs every frame until the sabers are gone.
void follow() {
    static bool isFollowing = false;
    if (isFollowing) {
        return;
    }
    isFollowing = true;
    BSML::MainThreadScheduler::ScheduleUntil(
        [] {
            if (!isHeld()) {
                return true;
            }
            if (heldPair->left.transform()->get_gameObject()->get_activeInHierarchy()) {
                heldPair->left.follow();
                heldPair->right.follow();
            }
            return false;
        },
        [] { isFollowing = false; });
}

void holdPair(const SaberChoice& choice, const SaberMesh& mesh) {
    GlobalNamespace::MenuPlayerController* player = findPlayer();
    if (!player) {
        return;
    }
    UnityW<GlobalNamespace::VRController> left = player->get_leftController();
    UnityW<GlobalNamespace::VRController> right = player->get_rightController();
    std::vector<safe_ptr<UnityEngine::Renderer*>> hidden;
    hideHandle(left, hidden);
    hideHandle(right, hidden);
    const std::optional<GlowLook> glow = glowOfMenu();
    heldPair = std::make_unique<HeldPair>(HeldPair{.choice = choice,
                                                   .left = SaberModel(mesh, handOf(left), glow),
                                                   .right = SaberModel(mesh, handOf(right), glow),
                                                   .hidden = std::move(hidden)});
    follow();
}

}

void showMenuSabers() {
    const SaberShelf& shelf = SaberLibrary::instance().shelf();
    const SaberSettings settings = shelf.settings();
    if (!isHeld() || heldPair->choice != settings.saber) {
        releasePair();
        // The game's own sabers, and those a level chooses, are not in the menu.
        if (const std::optional<SaberMesh> mesh = shelf.mesh(settings.saber, std::nullopt)) {
            holdPair(settings.saber, *mesh);
        }
    }
    if (!heldPair) {
        return;
    }
    const SaberColors colors = settings.colors.value_or(usualColors);
    heldPair->left.setColors(colors.left, colors.right);
    heldPair->right.setColors(colors.right, colors.left);
}

}
