#include "menu_screens.hpp"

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
    ProvideInitialViewControllers(centerPanel, sidePanel, nullptr, nullptr, nullptr);
}

void AutoChart::MenuFlowCoordinator::BackButtonWasPressed(HMUI::ViewController*) {
    _parentFlowCoordinator->DismissFlowCoordinator(this, HMUI::ViewController::AnimationDirection::Horizontal, nullptr, false);
}
