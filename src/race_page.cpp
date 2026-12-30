#include "race_page.hpp"

#include "dare_part.hpp"
#include "ghost_race.hpp"
#include "menu_widgets.hpp"

#include "TMPro/TextAlignmentOptions.hpp"
#include "TMPro/TextOverflowModes.hpp"
#include "UnityEngine/GameObject.hpp"
#include "UnityEngine/Vector4.hpp"

#include <algorithm>
#include <array>
#include <optional>
#include <string>
#include <vector>

namespace autochart {
namespace {

constexpr Box raceTitleBox{37, 26.5f, 62, 9};
constexpr Box stateBox{37, 20.4f, 62, 6};
constexpr Box firstRowBox{37, 14.2f, 62, 6.6f};
constexpr float rowDistance = 7.2f;
constexpr Box backBox{14.5f, -33.5f, 17, 7};
constexpr Box dareBox{37, -33.5f, 25, 7};
constexpr Box moreBox{59.5f, -33.5f, 17, 7};
constexpr float raceTitleFontSize = 5;
constexpr float rowFontSize = 3.8f;
// Between the edge of a row and its texts, and how much of it the accuracy takes.
constexpr float rowMargin = 4;
constexpr float accuracyWidth = 18;
constexpr std::size_t rowsPerPage = 6;

struct Entry {
    // Empty for racing nobody.
    std::optional<RaceOpponent> opponent;
    std::string name;
};

struct Row {
    ChoiceTile tile;
    UnityW<HMUI::CurvedTextMeshPro> accuracyText;
};

struct RacePage {
    UnityW<UnityEngine::GameObject> part;
    UnityW<HMUI::CurvedTextMeshPro> titleText;
    UnityW<HMUI::CurvedTextMeshPro> stateText;
    std::array<Row, rowsPerPage> rows;
    UnityW<UnityEngine::GameObject> morePart;
    UnityW<UnityEngine::GameObject> darePart;
    std::function<void()> onClose;
    // Whether the link's part takes the place of the list.
    bool isDaring = false;

    CommunityLevel level;
    Difficulty difficulty = Difficulty::Expert;
    std::size_t page = 0;
};

RacePage racePage;

const RaceOpponent* chosenOpponent() {
    return GhostRace::instance().opponentOn(racePage.level.archiveSha256, racePage.difficulty);
}

// Friends first, then the leaderboard, then the player's own best.
std::vector<Entry> opponentEntries() {
    const std::optional<RaceChoices>& choices = GhostRace::instance().choices();
    std::vector<Entry> result;
    if (!choices) {
        return result;
    }
    for (const RaceOpponent& opponent : choices->friends) {
        result.push_back({.opponent = opponent, .name = opponent.playerName});
    }
    for (const RaceOpponent& opponent : choices->others) {
        result.push_back({.opponent = opponent, .name = opponent.playerName});
    }
    if (choices->own) {
        result.push_back({.opponent = choices->own, .name = "Your best"});
    }
    return result;
}

std::vector<Entry> entries() {
    std::vector<Entry> result = opponentEntries();
    if (!result.empty() || chosenOpponent()) {
        result.insert(result.begin(), Entry{.name = "Nobody"});
    }
    return result;
}

std::string stateText(bool isEmpty) {
    if (!GhostRace::instance().failure().empty()) {
        return GhostRace::instance().failure();
    }
    if (!GhostRace::instance().choices()) {
        return "Loading";
    }
    if (isEmpty) {
        return "Nobody has a score here yet";
    }
    return "";
}

bool isChosen(const Entry& entry) {
    const RaceOpponent* chosen = chosenOpponent();
    if (!chosen || !entry.opponent) {
        return !chosen && !entry.opponent;
    }
    return chosen->playId == entry.opponent->playId;
}

void showRow(Row& row, const Entry& entry) {
    row.tile.setChosen(isChosen(entry));
    row.tile.text->set_text(entry.name);
    std::string accuracy;
    if (entry.opponent) {
        accuracy = accuracyText({.accuracy = entry.opponent->accuracy});
    }
    row.accuracyText->set_text(accuracy);
}

void setRowShown(Row& row, bool isShown) {
    row.tile.setShown(isShown);
    row.accuracyText->get_gameObject()->SetActive(isShown);
}

void chooseRow(std::size_t row) {
    const std::vector<Entry> shown = entries();
    const std::size_t index = racePage.page * rowsPerPage + row;
    if (index >= shown.size()) {
        return;
    }
    const std::optional<RaceOpponent>& opponent = shown[index].opponent;
    if (opponent) {
        GhostRace::instance().choose(racePage.level, racePage.difficulty, *opponent);
    } else {
        GhostRace::instance().switchOff();
    }
    racePage.onClose();
}

void showNextPage() {
    racePage.page++;
    showRacePage();
}

void showParts() {
    racePage.part->SetActive(!racePage.isDaring);
    setDarePartShown(racePage.isDaring);
}

void openDare() {
    const std::optional<RaceChoices>& choices = GhostRace::instance().choices();
    if (!choices || !choices->own) {
        return;
    }
    racePage.isDaring = true;
    openDarePart(choices->own->playId);
    showParts();
}

void closeDare() {
    racePage.isDaring = false;
    showParts();
}

void addDareButton(UnityEngine::Transform* part) {
    racePage.darePart = addPart(part, "AutoChartRaceDare");
    addSmallButton(racePage.darePart->get_transform(), "Dare a friend", dareBox, openDare);
}

void addRow(UnityEngine::Transform* part, std::size_t index) {
    Box box = firstRowBox;
    box.y -= rowDistance * static_cast<float>(index);
    Row& row = racePage.rows.at(index);
    row.tile = addChoiceTile(part, "", rowFontSize, box, [index] { chooseRow(index); });
    BSML::ClickableText* name = row.tile.text.ptr();
    // Names come from the site and are no markup.
    name->set_richText(false);
    name->set_alignment(TMPro::TextAlignmentOptions::Left);
    name->set_overflowMode(TMPro::TextOverflowModes::Ellipsis);
    name->set_margin({rowMargin, 0, rowMargin + accuracyWidth, 0});
    box.width -= 2 * rowMargin;
    row.accuracyText = addText(part, rowFontSize, box, activeColor);
    row.accuracyText->set_alignment(TMPro::TextAlignmentOptions::Right);
}

}

void addRacePart(UnityEngine::Transform* root) {
    racePage.part = addPart(root, "AutoChartRace");
    UnityEngine::Transform* part = racePage.part->get_transform();
    racePage.titleText = addText(part, raceTitleFontSize, raceTitleBox, activeColor);
    racePage.stateText = addText(part, statusFontSize, stateBox, mutedColor);
    for (std::size_t row = 0; row < rowsPerPage; row++) {
        addRow(part, row);
    }
    racePage.morePart = addPart(part, "AutoChartRaceMore");
    addSmallButton(racePage.morePart->get_transform(), "More", moreBox, showNextPage);
    addSmallButton(part, "Back", backBox, [] { racePage.onClose(); });
    addDareButton(part);
    addDarePart(root, closeDare);
    setRacePageShown(false);
}

void openRacePage(const CommunityLevel& level, Difficulty difficulty, const std::function<void()>& onClose) {
    racePage.onClose = onClose;
    racePage.isDaring = false;
    racePage.level = level;
    racePage.difficulty = difficulty;
    racePage.page = 0;
    GhostRace::instance().loadChoices(level, difficulty);
}

void showRacePage() {
    const std::vector<Entry> shown = entries();
    if (racePage.page * rowsPerPage >= shown.size()) {
        racePage.page = 0;
    }
    racePage.titleText->set_text("Race on " + std::string(difficultyLabel(racePage.difficulty)));
    racePage.stateText->set_text(stateText(shown.empty()));
    racePage.morePart->SetActive(shown.size() > rowsPerPage);
    const std::optional<RaceChoices>& choices = GhostRace::instance().choices();
    racePage.darePart->SetActive(choices && choices->own);
    for (std::size_t row = 0; row < rowsPerPage; row++) {
        const std::size_t index = racePage.page * rowsPerPage + row;
        setRowShown(racePage.rows.at(row), index < shown.size());
        if (index < shown.size()) {
            showRow(racePage.rows.at(row), shown[index]);
        }
    }
}

void setRacePageShown(bool isShown) {
    if (!isShown) {
        racePage.isDaring = false;
    }
    racePage.part->SetActive(isShown && !racePage.isDaring);
    setDarePartShown(isShown && racePage.isDaring);
}

}
