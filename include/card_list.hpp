#pragma once

#include "menu_widgets.hpp"

#include "bsml/shared/BSML.hpp"

#include <filesystem>
#include <functional>
#include <string>
#include <vector>

// The card of something that holds levels, such as a friend, the weekly challenge or a playlist: what it is at the
// top and its levels in a list of their own below. Main thread only.
namespace autochart {

// The buttons at the top of a level's card. The back button is for levels that were opened from a card as this one.
constexpr Box cardRaceBox{14, 26.5f, 18, 7};
constexpr Box cardOpponentBox{14, 20.5f, 20, 7};
constexpr Box cardBackBox{60, 26.5f, 18, 7};

class CardHeader {
public:
    void build(UnityEngine::Transform* root);
    // The texts may come from players.
    void show(const std::filesystem::path& cover, const std::string& title, const std::string& subtitle, const std::string& detail);

private:
    UnityW<HMUI::ImageView> image;
    UnityW<HMUI::CurvedTextMeshPro> titleText;
    UnityW<HMUI::CurvedTextMeshPro> subtitleText;
    UnityW<HMUI::CurvedTextMeshPro> detailText;
};

struct CardRow {
    std::string title;
    std::string detail;
    std::filesystem::path cover;

    bool operator==(const CardRow&) const = default;
};

class CardList {
public:
    void build(UnityEngine::Transform* root, const std::function<void(int)>& onPressed);
    // Scrolls to the top for another owner only. Has to be visible already.
    void show(const std::string& owner, const std::vector<CardRow>& rows);

private:
    UnityW<BSML::CustomListTableData> list;
    std::string shownOwner;
    std::vector<CardRow> shownRows;
};

}
