#pragma once

#include "HMUI/FlowCoordinator.hpp"
#include "HMUI/ViewController.hpp"
#include "custom-types/shared/macros.hpp"

// The mod's menu as the game builds its own: the songs in the center, the account and options to the left and the
// ways of playing to the right.
// custom-types overrides the game's methods by declaring them anew.
// NOLINTBEGIN(bugprone-derived-method-shadowing-base-method)
DECLARE_CLASS_CODEGEN(AutoChart, MenuViewController, HMUI::ViewController) {
    DECLARE_OVERRIDE_METHOD_MATCH(void, DidActivate, &HMUI::ViewController::DidActivate, bool firstActivation, bool addedToHierarchy,
                                  bool screenSystemEnabling);
};

DECLARE_CLASS_CODEGEN(AutoChart, MenuFlowCoordinator, HMUI::FlowCoordinator) {
    DECLARE_INSTANCE_FIELD(HMUI::ViewController*, centerPanel);
    DECLARE_INSTANCE_FIELD(HMUI::ViewController*, sidePanel);
    DECLARE_INSTANCE_FIELD(HMUI::ViewController*, accessibilityPanel);

    DECLARE_OVERRIDE_METHOD_MATCH(void, DidActivate, &HMUI::FlowCoordinator::DidActivate, bool firstActivation, bool addedToHierarchy,
                                  bool screenSystemEnabling);
    DECLARE_OVERRIDE_METHOD_MATCH(void, BackButtonWasPressed, &HMUI::FlowCoordinator::BackButtonWasPressed,
                                  HMUI::ViewController* topViewController);
};
// NOLINTEND(bugprone-derived-method-shadowing-base-method)

namespace autochart {

// Builds the panel of the account and options.
HMUI::ViewController* createSidePanel();
// Each time the center panel appears.
void activateMenu(HMUI::ViewController* viewController, bool firstActivation, bool addedToHierarchy);

}
