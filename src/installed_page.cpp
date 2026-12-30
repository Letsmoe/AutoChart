#include "installed_page.hpp"

#include "autochart/level_songs.hpp"
#include "autochart/song_library.hpp"
#include "installed_levels.hpp"
#include "level_options.hpp"
#include "menu_widgets.hpp"
#include "paths.hpp"

#include <algorithm>
#include <iterator>
#include <memory>
#include <vector>

namespace autochart {
namespace {

constexpr Box statusBox{37, -9.5f, 62, 8};

struct Card {
    UnityW<UnityEngine::GameObject> part;
    // Hidden while there is no level.
    UnityW<UnityEngine::GameObject> choicePart;
    UnityW<HMUI::ImageView> cover;
    UnityW<HMUI::CurvedTextMeshPro> titleText;
    UnityW<HMUI::CurvedTextMeshPro> artistText;
    UnityW<HMUI::CurvedTextMeshPro> statusText;
    std::shared_ptr<DifficultyChoice> difficulty;
    UnityW<UnityEngine::UI::Button> generateButton;
};

Card card;
std::string searchText;
std::vector<InstalledLevel> listed;
std::filesystem::path selectedFolder;
// Shown in place of the level's difficulties.
std::string notice;

InstalledLevels& library() {
    return InstalledLevels::instance();
}

void listLevels() {
    listed.clear();
    std::ranges::copy_if(library().levels(), std::back_inserter(listed),
                         [](const InstalledLevel& level) { return missingWords(level.artist + " " + level.title, searchText) == 0; });
    if (!selectedInstalledRow() && !listed.empty()) {
        selectedFolder = listed.front().folder;
        notice.clear();
    }
}

std::string statusText(const InstalledLevel& level) {
    if (!notice.empty()) {
        return notice;
    }
    return existingDifficultiesText(library().difficulties(level));
}

void generate() {
    const std::optional<int> row = selectedInstalledRow();
    if (!row || library().isTaking()) {
        return;
    }
    notice = "Getting ready";
    library().takeSong(listed.at(*row));
    showInstalledCard();
}

}

void buildInstalledCard(UnityEngine::Transform* root) {
    card.part = addPart(root, "AutoChartInstalled");
    UnityEngine::Transform* part = card.part->get_transform();
    card.cover = addImage(part, loadSprite(paths::defaultCover), coverBox, activeColor);
    card.titleText = addText(part, titleFontSize, titleBox, activeColor);
    card.artistText = addText(part, artistFontSize, artistBox, mutedColor);
    card.choicePart = addPart(part, "AutoChartInstalledChoice");
    UnityEngine::Transform* choicePart = card.choicePart->get_transform();
    card.statusText = addText(choicePart, statusFontSize, statusBox, mutedColor);
    card.difficulty = addDifficultyChoice(choicePart, [] { notice.clear(); });
    card.generateButton = addMainButton(choicePart, "Generate", generate);
    place(card.generateButton.ptr(), lowActionBox);
    card.part->SetActive(false);
}

void showInstalledCard() {
    card.part->SetActive(true);
    const std::optional<int> row = selectedInstalledRow();
    card.choicePart->SetActive(row.has_value());
    if (!row) {
        card.titleText->set_text("No levels here");
        card.artistText->set_text("");
        card.cover->set_sprite(loadSprite(paths::defaultCover));
        return;
    }
    const InstalledLevel& level = listed.at(*row);
    card.titleText->set_text(level.title);
    card.artistText->set_text(level.artist);
    card.cover->set_sprite(loadSprite(library().cover(level)));
    card.statusText->set_text(statusText(level));
    card.generateButton->set_interactable(!library().isTaking());
    card.difficulty->show();
}

void hideInstalledCard() {
    card.part->SetActive(false);
}

void clearInstalledNotice() {
    notice.clear();
}

void searchInstalled(const std::string& query) {
    searchText = query;
    library().refresh();
}

ListW<BSML::CustomCellInfo*> installedRows() {
    listLevels();
    auto cells = ListW<BSML::CustomCellInfo*>::New();
    for (const InstalledLevel& level : listed) {
        cells->Add(BSML::CustomCellInfo::construct(level.title, level.artist, loadSprite(library().cover(level))));
    }
    return cells;
}

std::optional<int> selectedInstalledRow() {
    const auto row = std::ranges::find(listed, selectedFolder, &InstalledLevel::folder);
    if (row == listed.end()) {
        return std::nullopt;
    }
    return static_cast<int>(row - listed.begin());
}

void selectInstalledRow(int row) {
    if (row < 0 || row >= static_cast<int>(listed.size())) {
        return;
    }
    selectedFolder = listed.at(row).folder;
    notice.clear();
    showInstalledCard();
}

void showInstalledNotice(const std::string& text) {
    notice = text;
}

}
