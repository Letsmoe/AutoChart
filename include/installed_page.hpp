#pragma once

#include "bsml/shared/BSML.hpp"

#include "UnityEngine/Transform.hpp"

#include <optional>
#include <string>

// The menu's page with the levels that others made, where more difficulties are generated for their songs.
// Main thread only.
namespace autochart {

void buildInstalledCard(UnityEngine::Transform* root);
void showInstalledCard();
void hideInstalledCard();
// Shown in place of the level's difficulties.
void showInstalledNotice(const std::string& text);
void clearInstalledNotice();

void searchInstalled(const std::string& query);
// Selects the first level if none of them is.
ListW<BSML::CustomCellInfo*> installedRows();
// Empty if there are none.
std::optional<int> selectedInstalledRow();
void selectInstalledRow(int row);

}
