#pragma once

#include "autochart/chart.hpp"

#include "HMUI/CurvedTextMeshPro.hpp"
#include "HMUI/ImageView.hpp"
#include "HMUI/TextSegmentedControl.hpp"
#include "UnityEngine/Color.hpp"
#include "UnityEngine/GameObject.hpp"
#include "UnityEngine/RectTransform.hpp"
#include "UnityEngine/Sprite.hpp"
#include "UnityEngine/Transform.hpp"
#include "UnityEngine/UI/Button.hpp"
#include "bsml/shared/BSML/Components/ClickableText.hpp"
#include "bsml/shared/BSML/Components/Settings/DropdownListSetting.hpp"

#include <filesystem>
#include <functional>
#include <string>
#include <string_view>
#include <vector>

// What the pages of the mod's menu are built from. Main thread only.
namespace autochart {

// Position of an element's centre relative to the panel's centre, and its size, in canvas units.
// The panel is about 160 wide; the title bar covers it above y = 34.
struct Box {
    float x;
    float y;
    float width;
    float height;
};

// Where every page's card has its parts.
constexpr Box cardBox{37, -4, 68, 72};
constexpr Box coverBox{37, 19, 22, 22};
constexpr Box titleBox{37, 2.5f, 62, 11};
constexpr Box artistBox{37, -3, 62, 8};
constexpr Box actionBox{37, -25.5f, 46, 10};
// Where a card has the density above it.
constexpr Box lowActionBox{37, -32.5f, 46, 9};

constexpr float titleFontSize = 5.5f;
constexpr float artistFontSize = 3.6f;
constexpr float statusFontSize = 3.4f;

constexpr UnityEngine::Color activeColor{1, 1, 1, 1};
constexpr UnityEngine::Color mutedColor{0.65f, 0.7f, 0.78f, 1};
constexpr UnityEngine::Color tileColor{1, 1, 1, 0.07f};
constexpr UnityEngine::Color chosenTileColor{0, 0.55f, 1, 0.75f};
// The logo's colours.
constexpr UnityEngine::Color pinkColor{1, 0.18f, 0.49f, 1};
constexpr UnityEngine::Color cyanColor{0.18f, 0.84f, 1, 1};

// Null if the image cannot be read.
UnityEngine::Sprite* loadSprite(const std::filesystem::path& image);

void place(UnityEngine::RectTransform* element, const Box& box);
void place(UnityEngine::UI::Button* button, const Box& box);

HMUI::CurvedTextMeshPro* addText(UnityEngine::Transform* root, float fontSize, const Box& box, UnityEngine::Color color);
HMUI::ImageView* addImage(UnityEngine::Transform* root, UnityEngine::Sprite* sprite, const Box& box, UnityEngine::Color color);
BSML::ClickableText* addClickableText(UnityEngine::Transform* root, const std::string& text, float fontSize, const Box& box,
                                      const std::function<void()>& onClick);
UnityEngine::UI::Button* addMainButton(UnityEngine::Transform* root, const std::string& text, const std::function<void()>& onClick);
UnityEngine::UI::Button* addSmallButton(UnityEngine::Transform* root, const std::string& text, const Box& box,
                                        const std::function<void()>& onClick);

// A group that is shown and hidden together. Shows its children where they would be on the panel itself.
UnityEngine::GameObject* addPart(UnityEngine::Transform* root, const char* name);

// The rounded panel that the text of a card stands on.
HMUI::ImageView* addBackground(UnityEngine::Transform* root, const Box& box);
// A rounded surface on that panel, which lets clicks through.
HMUI::ImageView* addTile(UnityEngine::Transform* root, const Box& box, UnityEngine::Color color);

// One of several tiles of which one is chosen.
struct ChoiceTile {
    UnityW<HMUI::ImageView> tile;
    UnityW<BSML::ClickableText> text;

    void setChosen(bool isChosen);
    void setShown(bool isShown);
};

ChoiceTile addChoiceTile(UnityEngine::Transform* root, const std::string& text, float fontSize, const Box& box,
                         const std::function<void()>& onClick);

HMUI::TextSegmentedControl* addSegments(UnityEngine::Transform* root, const std::vector<std::string_view>& names, int selected,
                                        const Box& box, const std::function<void(int)>& onSelected);
void setSegments(HMUI::TextSegmentedControl* control, const std::vector<std::string_view>& names, int selected);

// Shows only the chosen name until it is opened.
BSML::DropdownListSetting* addSelect(UnityEngine::Transform* root, const std::string& label, std::vector<std::string_view> names,
                                     int selected, const Box& box, const std::function<void(int)>& onSelected);
void setSelect(BSML::DropdownListSetting* select, int selected);

struct ProgressBar {
    Box box{};
    UnityW<HMUI::ImageView> fill;

    void show(float fraction);
};

ProgressBar addProgressBar(UnityEngine::Transform* root, const Box& box);

}
