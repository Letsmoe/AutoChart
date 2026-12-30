#include "menu_screens.hpp"

#include "accessibility_controls.hpp"
#include "level_queue.hpp"

#include "bsml/shared/Helpers/creation.hpp"

DEFINE_TYPE(AutoChart, MenuViewController);
DEFINE_TYPE(AutoChart, MenuFlowCoordinator);

void AutoChart::MenuViewController::DidActivate(bool firstActivation, bool addedToHierarchy, bool) {
    autochart::activateMenu(this, firstActivation, addedToHierarchy);
}

void AutoChart::MenuFlowCoordinator::DidActivate(bool firstActivation, bool, bool) {
    if (!firstActivation) {
        return;
    }
    SetTitle("AutoChart", HMUI::ViewController::AnimationType::In);
    set_showBackButton(true);
    centerPanel = BSML::Helpers::CreateViewController<AutoChart::MenuViewController*>();
    sidePanel = autochart::createSidePanel();
    accessibilityPanel = autochart::createAccessibilityPanel();
    ProvideInitialViewControllers(centerPanel, sidePanel, accessibilityPanel, nullptr, nullptr);
}

void AutoChart::MenuFlowCoordinator::BackButtonWasPressed(HMUI::ViewController*) {
    // No level may start while the player is somewhere else.
    autochart::LevelQueue::instance().pause();
    _parentFlowCoordinator->DismissFlowCoordinator(this, HMUI::ViewController::AnimationDirection::Horizontal, nullptr, false);
}
