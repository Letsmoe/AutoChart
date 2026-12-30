#include "accessibility_controls.hpp"

#include "accessible_run.hpp"
#include "menu_widgets.hpp"
#include "update_part.hpp"

#include "bsml/shared/BSML-Lite.hpp"
#include "bsml/shared/BSML.hpp"
#include "bsml/shared/BSML/Components/Settings/ToggleSetting.hpp"
#include "bsml/shared/Helpers/creation.hpp"

#include "UnityEngine/GameObject.hpp"

#include <array>

namespace autochart {
namespace {

constexpr Box panelBox{0, -1.5f, 70, 50};
constexpr Box headingBox{0, 17, 62, 8};
constexpr Box firstHandBox{-21, 6.5f, 20, 9};
constexpr float handDistance = 21;
constexpr Box seatedBox{0, -4, 62, 9};
constexpr Box crouchingBox{0, -14, 62, 9};
constexpr Box signBox{0, -22, 62, 6};
// Between the edge of a switch's row and its name.
constexpr float rowMargin = 4;

constexpr float headingFontSize = 5.5f;
constexpr float handFontSize = 3.8f;
constexpr float signFontSize = 3.4f;

// The order of handChoice.
constexpr std::array<const char*, 3> handNames{"Both hands", "Left only", "Right only"};

struct Controls {
    std::array<ChoiceTile, handNames.size()> hands;
    UnityW<BSML::ToggleSetting> seated;
    UnityW<BSML::ToggleSetting> withoutCrouching;
    UnityW<HMUI::CurvedTextMeshPro> sign;
};

Controls panelControls;
Controls tabControls;
std::function<void()> changeListener;

int handChoice(const std::optional<Hand>& hand) {
    if (!hand) {
        return 0;
    }
    return 1 + static_cast<int>(*hand);
}

std::optional<Hand> handOfChoice(int choice) {
    if (choice == 0) {
        return std::nullopt;
    }
    return static_cast<Hand>(choice - 1);
}

void showHandsAndSign(Controls& controls) {
    const AccessibleOptions options = accessibleOptions();
    const int chosen = handChoice(options.oneHand);
    for (int choice = 0; choice < static_cast<int>(controls.hands.size()); choice++) {
        controls.hands.at(choice).setChosen(choice == chosen);
    }
    controls.sign->get_gameObject()->SetActive(options.any());
}

void show(Controls& controls) {
    if (!controls.sign) {
        return;
    }
    const AccessibleOptions options = accessibleOptions();
    controls.seated->set_Value(options.isSeated);
    controls.withoutCrouching->set_Value(options.isWithoutCrouching);
    showHandsAndSign(controls);
}

void change(Controls& controls, const std::function<void(AccessibleOptions&)>& apply) {
    AccessibleOptions options = accessibleOptions();
    apply(options);
    setAccessibleOptions(options);
    showHandsAndSign(controls);
    if (changeListener) {
        changeListener();
    }
}

void addHand(UnityEngine::Transform* root, Controls& controls, int choice) {
    Box box = firstHandBox;
    box.x += static_cast<float>(choice) * handDistance;
    controls.hands.at(choice) = addChoiceTile(root, handNames.at(choice), handFontSize, box, [&controls, choice] {
        change(controls, [choice](AccessibleOptions& changed) { changed.oneHand = handOfChoice(choice); });
    });
}

UnityW<BSML::ToggleSetting> addToggle(UnityEngine::Transform* root, const char* name, Box box, bool isOn,
                                      const std::function<void(bool)>& onToggle) {
    addTile(root, box, tileColor);
    auto* toggle = BSML::Lite::CreateToggle(root, name, isOn, onToggle);
    box.width -= 2 * rowMargin;
    place(toggle->get_transform().cast<UnityEngine::RectTransform>(), box);
    return toggle;
}

void build(UnityEngine::Transform* root, Controls& controls) {
    const AccessibleOptions options = accessibleOptions();
    addText(root, headingFontSize, headingBox, activeColor)->set_text("Play your way");
    for (int choice = 0; choice < static_cast<int>(handNames.size()); choice++) {
        addHand(root, controls, choice);
    }
    controls.seated = addToggle(root, "Seated", seatedBox, options.isSeated,
                                [&](bool isOn) { change(controls, [isOn](AccessibleOptions& changed) { changed.isSeated = isOn; }); });
    controls.withoutCrouching = addToggle(root, "No crouching", crouchingBox, options.isWithoutCrouching, [&](bool isOn) {
        change(controls, [isOn](AccessibleOptions& changed) { changed.isWithoutCrouching = isOn; });
    });
    controls.sign = addText(root, signFontSize, signBox, pinkColor);
    controls.sign->set_text("Runs with these don't count");
    showHandsAndSign(controls);
}

void activateTab(UnityEngine::GameObject* host, bool firstActivation) {
    if (firstActivation) {
        build(host->get_transform(), tabControls);
        return;
    }
    show(tabControls);
}

}

void registerAccessibilityTab() {
    BSML::Register::RegisterGameplaySetupTab("AutoChart", activateTab);
}

HMUI::ViewController* createAccessibilityPanel() {
    auto* viewController = BSML::Helpers::CreateViewController<HMUI::ViewController*>();
    UnityEngine::Transform* root = viewController->get_transform();
    addBackground(root, panelBox);
    build(root, panelControls);
    buildUpdatePart(root);
    return viewController;
}

void showAccessibilityPanel() {
    show(panelControls);
}

void setAccessibilityListener(const std::function<void()>& listener) {
    changeListener = listener;
}

}
