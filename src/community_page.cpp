#include "community_page.hpp"

#include "community_library.hpp"
#include "importer.hpp"
#include "level_boards.hpp"
#include "level_player.hpp"
#include "menu_widgets.hpp"
#include "paths.hpp"
#include "song_preview.hpp"

#include "bsml/shared/BSML-Lite.hpp"

#include "TMPro/TextAlignmentOptions.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <string>
#include <vector>

namespace autochart {
namespace {

constexpr Box mapperBox{37, -7.5f, 62, 7.5f};
constexpr Box licenceBox{37, -11.5f, 62, 7.5f};
constexpr Box difficultyBox{37, -17, 62, 6.5f};
constexpr Box statusBox{37, -34, 62, 8};
constexpr Box stepBox{37, -19, 62, 8};
constexpr Box progressBox{37, -24, 56, 1.8f};
constexpr Box cancelBox{37, -32, 26, 7};

constexpr Box scoresBox{60, 19, 18, 7};

constexpr Box boardTitleBox{37, 27, 62, 9};
constexpr Box boardStateBox{37, 20.5f, 62, 8};
constexpr Box firstPlayerBox{21, 14, 30, 7};
constexpr Box firstScoreBox{53, 14, 32, 7};
constexpr Box backBox{37, -32, 26, 7};
constexpr float placeHeight = 4.5f;
// The last line is the player's own.
constexpr std::size_t placeLines = 9;

constexpr float creditFontSize = 3.2f;

struct PlaceLine {
    UnityW<HMUI::CurvedTextMeshPro> playerText;
    UnityW<HMUI::CurvedTextMeshPro> scoreText;
};

struct Card {
    UnityW<UnityEngine::GameObject> part;
    UnityW<UnityEngine::GameObject> levelPart;
    UnityW<UnityEngine::GameObject> scoresPart;
    UnityW<UnityEngine::GameObject> boardPart;
    UnityW<UnityEngine::GameObject> choicePart;
    UnityW<UnityEngine::GameObject> downloadPart;

    UnityW<HMUI::ImageView> cover;
    UnityW<HMUI::CurvedTextMeshPro> titleText;
    UnityW<HMUI::CurvedTextMeshPro> artistText;
    UnityW<HMUI::CurvedTextMeshPro> mapperText;
    UnityW<HMUI::CurvedTextMeshPro> licenceText;

    UnityW<HMUI::TextSegmentedControl> difficultySegments;
    UnityW<UnityEngine::UI::Button> playButton;
    UnityW<UnityEngine::UI::Button> downloadButton;
    UnityW<HMUI::CurvedTextMeshPro> statusText;

    UnityW<HMUI::CurvedTextMeshPro> stepText;
    ProgressBar progressBar;

    UnityW<HMUI::CurvedTextMeshPro> boardTitleText;
    UnityW<HMUI::CurvedTextMeshPro> boardStateText;
    std::array<PlaceLine, placeLines> placeLines;
};

Card card;
// Stays selected when another search does not find it.
std::optional<CommunityLevel> selectedLevel;
// Among the selected level's own.
std::size_t selectedDifficulty = 0;
std::string notice;
// Whether the leaderboard takes the place of the level.
bool isBoardOpen = false;

CommunityLibrary& library() {
    return CommunityLibrary::instance();
}

const CommunityDifficulty& chosenDifficulty() {
    return selectedLevel->difficulties.at(selectedDifficulty);
}

std::string_view segmentName(const CommunityDifficulty& entry) {
    if (entry.difficulty == Difficulty::ExpertPlus) {
        return "Expert+";
    }
    return difficultyName(entry.difficulty);
}

void showDifficulties() {
    std::vector<std::string_view> names;
    std::ranges::transform(selectedLevel->difficulties, std::back_inserter(names), segmentName);
    setSegments(card.difficultySegments, names, static_cast<int>(selectedDifficulty));
}

void select(const CommunityLevel& level) {
    selectedLevel = level;
    selectedDifficulty = closestDifficulty(level, Importer::instance().chosenSettings().difficulty);
    notice.clear();
    isBoardOpen = false;
    showDifficulties();
}

// The song comes with the level.
void playPreview() {
    if (const std::optional<std::filesystem::path> song = library().songFile(*selectedLevel)) {
        SongPreview::instance().play(*song);
        return;
    }
    SongPreview::instance().stop();
}

std::string rowDetail(const CommunityLevel& level) {
    std::string state;
    if (library().isDownloading(level)) {
        state = "Downloading - ";
    }
    if (library().isInstalled(level)) {
        state = "Downloaded - ";
    }
    if (level.artist.empty()) {
        return state + level.mapper;
    }
    return state + level.artist;
}

// Null when all levels are listed.
BSML::CustomCellInfo* searchRow() {
    UnityEngine::Sprite* cover = loadSprite(paths::defaultCover);
    switch (library().searchState()) {
        case SearchState::Searching:
            return BSML::CustomCellInfo::construct("Loading levels", "", cover);
        case SearchState::Failed:
            return BSML::CustomCellInfo::construct("Tap to try again", library().searchFailure(), cover);
        case SearchState::HasMore:
            return BSML::CustomCellInfo::construct("More levels", "Tap to load them", cover);
        case SearchState::Complete:
            break;
    }
    if (library().levels().empty()) {
        return BSML::CustomCellInfo::construct("Nothing found", "Try another search", cover);
    }
    return nullptr;
}

std::string statusText() {
    if (!notice.empty()) {
        return notice;
    }
    if (const std::string failure = library().downloadFailure(*selectedLevel); !failure.empty()) {
        return failure;
    }
    if (library().isInstalled(*selectedLevel)) {
        return scoreText(library().levelFolder(*selectedLevel), chosenDifficulty().difficulty);
    }
    return notesText(chosenDifficulty());
}

void showNotice(const std::string& text) {
    notice = text;
    if (card.part && card.part->get_activeSelf()) {
        showCommunityCard();
    }
}

void playSelectedLevel() {
    notice.clear();
    playLevel(library().levelFolder(*selectedLevel), chosenDifficulty().difficulty, showNotice);
}

void chooseDifficulty(int index) {
    if (!selectedLevel || index < 0 || index >= static_cast<int>(selectedLevel->difficulties.size())) {
        return;
    }
    selectedDifficulty = index;
    notice.clear();
    showCommunityCard();
}

std::string boardStateText() {
    const std::string difficulty(segmentName(chosenDifficulty()));
    const std::optional<LevelBoard>& board = LevelBoards::instance().board();
    if (!LevelBoards::instance().failure().empty()) {
        return LevelBoards::instance().failure();
    }
    if (!board) {
        return difficulty + ", loading";
    }
    if (board->places.empty()) {
        return difficulty + ", no scores yet";
    }
    std::array<char, 32> stars{};
    std::snprintf(stars.data(), stars.size(), ", %.2f stars", board->stars);
    return difficulty + stars.data();
}

// The best ones, and in the last line the player's own if it is none of them.
std::vector<BoardPlace> shownPlaces() {
    const std::optional<LevelBoard>& board = LevelBoards::instance().board();
    if (!board) {
        return {};
    }
    std::vector<BoardPlace> places = board->places;
    if (places.size() > placeLines) {
        places.resize(placeLines);
    }
    if (board->own && board->own->place > static_cast<int>(places.size())) {
        places.resize(std::min(places.size(), placeLines - 1));
        places.push_back(*board->own);
    }
    return places;
}

void showPlace(PlaceLine& line, const BoardPlace& place) {
    const std::optional<LevelBoard>& board = LevelBoards::instance().board();
    UnityEngine::Color color = mutedColor;
    if (board->own && board->own->place == place.place) {
        color = cyanColor;
    }
    line.playerText->set_text(placeText(place));
    line.playerText->set_color(color);
    line.scoreText->set_text(accuracyText(place));
    line.scoreText->set_color(color);
}

void showBoard() {
    card.boardTitleText->set_text(selectedLevel->title);
    card.boardStateText->set_text(boardStateText());
    for (PlaceLine& line : card.placeLines) {
        line.playerText->set_text("");
        line.scoreText->set_text("");
    }
    const std::vector<BoardPlace> places = shownPlaces();
    for (std::size_t index = 0; index < places.size(); index++) {
        showPlace(card.placeLines.at(index), places[index]);
    }
}

void openBoard() {
    isBoardOpen = true;
    LevelBoards::instance().load(*selectedLevel, chosenDifficulty().difficulty);
    showCommunityCard();
}

void closeBoard() {
    isBoardOpen = false;
    showCommunityCard();
}

void showBoardChange() {
    if (isBoardOpen && card.part && card.part->get_activeSelf()) {
        showCommunityCard();
    }
}

// Takes the place of a level's card.
void showEmptyCard() {
    card.scoresPart->SetActive(false);
    card.cover->set_sprite(loadSprite(paths::defaultCover));
    card.titleText->set_text("Community levels");
    card.artistText->set_text("Made and shared by other players");
    card.mapperText->set_text("");
    card.licenceText->set_text("");
    card.choicePart->SetActive(false);
    card.downloadPart->SetActive(false);
}

void showLevel(const CommunityLevel& level) {
    card.scoresPart->SetActive(true);
    card.cover->set_sprite(loadSprite(library().cover(level)));
    card.titleText->set_text(level.title);
    card.artistText->set_text(level.artist);
    card.mapperText->set_text(mapperText(level));
    card.licenceText->set_text(licenceText(level));

    const bool isDownloading = library().isDownloading(level);
    const bool isInstalled = library().isInstalled(level);
    card.downloadPart->SetActive(isDownloading);
    card.choicePart->SetActive(!isDownloading);
    card.playButton->get_gameObject()->SetActive(isInstalled);
    card.downloadButton->get_gameObject()->SetActive(!isInstalled);
    card.statusText->set_text(statusText());
}

void addChoicePart(UnityEngine::Transform* root) {
    card.choicePart = addPart(root, "AutoChartCommunityChoice");
    UnityEngine::Transform* part = card.choicePart->get_transform();
    card.difficultySegments = addSegments(part, {"Easy"}, 0, difficultyBox, chooseDifficulty);
    card.playButton = addMainButton(part, "Play", playSelectedLevel);
    card.downloadButton = addMainButton(part, "Download", [] { library().download(*selectedLevel); });
    card.statusText = addText(part, statusFontSize, statusBox, mutedColor);
}

void addDownloadPart(UnityEngine::Transform* root) {
    card.downloadPart = addPart(root, "AutoChartCommunityDownload");
    UnityEngine::Transform* part = card.downloadPart->get_transform();
    card.stepText = addText(part, artistFontSize, stepBox, activeColor);
    card.progressBar = addProgressBar(part, progressBox);
    addSmallButton(part, "Cancel", cancelBox, [] { library().cancelDownload(*selectedLevel); });
}

HMUI::CurvedTextMeshPro* addPlaceText(UnityEngine::Transform* root, Box box, std::size_t line, TMPro::TextAlignmentOptions alignment) {
    box.y -= placeHeight * static_cast<float>(line);
    auto* text = addText(root, creditFontSize, box, mutedColor);
    text->set_alignment(alignment);
    // Names come from the site and are no markup.
    text->set_richText(false);
    return text;
}

void addBoardPart(UnityEngine::Transform* root) {
    card.boardPart = addPart(root, "AutoChartCommunityBoard");
    UnityEngine::Transform* part = card.boardPart->get_transform();
    card.boardTitleText = addText(part, artistFontSize, boardTitleBox, activeColor);
    card.boardTitleText->set_richText(false);
    card.boardStateText = addText(part, statusFontSize, boardStateBox, mutedColor);
    for (std::size_t line = 0; line < placeLines; line++) {
        card.placeLines.at(line) = {
            .playerText = addPlaceText(part, firstPlayerBox, line, TMPro::TextAlignmentOptions::Left),
            .scoreText = addPlaceText(part, firstScoreBox, line, TMPro::TextAlignmentOptions::Right),
        };
    }
    addSmallButton(part, "Back", backBox, closeBoard);
    LevelBoards::instance().onChanged = showBoardChange;
}

void addLevelPart(UnityEngine::Transform* root) {
    card.levelPart = addPart(root, "AutoChartCommunityLevel");
    UnityEngine::Transform* part = card.levelPart->get_transform();
    card.cover = addImage(part, loadSprite(paths::defaultCover), coverBox, activeColor);
    card.titleText = addText(part, titleFontSize, titleBox, activeColor);
    card.artistText = addText(part, artistFontSize, artistBox, mutedColor);
    card.mapperText = addText(part, creditFontSize, mapperBox, mutedColor);
    card.licenceText = addText(part, creditFontSize, licenceBox, mutedColor);
    card.scoresPart = addPart(part, "AutoChartCommunityScores");
    addSmallButton(card.scoresPart->get_transform(), "Scores", scoresBox, openBoard);
    addChoicePart(part);
    addDownloadPart(part);
}

}

void buildCommunityCard(UnityEngine::Transform* root) {
    card.part = addPart(root, "AutoChartCommunity");
    UnityEngine::Transform* part = card.part->get_transform();
    addLevelPart(part);
    addBoardPart(part);
    if (selectedLevel) {
        showDifficulties();
    }
    card.part->SetActive(false);
}

void showCommunityCard() {
    const bool isBoardShown = isBoardOpen && selectedLevel;
    card.part->SetActive(true);
    card.levelPart->SetActive(!isBoardShown);
    card.boardPart->SetActive(isBoardShown);
    if (!selectedLevel) {
        showEmptyCard();
        return;
    }
    if (isBoardShown) {
        showBoard();
        return;
    }
    showLevel(*selectedLevel);
}

void hideCommunityCard() {
    card.part->SetActive(false);
}

void clearCommunityNotice() {
    notice.clear();
}

void animateCommunityCard() {
    if (!selectedLevel || !library().isDownloading(*selectedLevel)) {
        return;
    }
    const double progress = library().downloadProgress(*selectedLevel);
    card.progressBar.show(static_cast<float>(progress));
    card.stepText->set_text("Downloading, " + std::to_string(std::lround(progress * 100)) + "%");
}

ListW<BSML::CustomCellInfo*> communityRows() {
    if (!selectedLevel && !library().levels().empty()) {
        select(library().levels().front());
    }
    auto rows = ListW<BSML::CustomCellInfo*>::New();
    for (const CommunityLevel& level : library().levels()) {
        rows->Add(BSML::CustomCellInfo::construct(level.title, rowDetail(level), loadSprite(library().cover(level))));
    }
    if (BSML::CustomCellInfo* row = searchRow()) {
        rows->Add(row);
    }
    return rows;
}

std::optional<int> selectedCommunityRow() {
    const std::vector<CommunityLevel>& levels = library().levels();
    if (!selectedLevel) {
        return std::nullopt;
    }
    const auto row = std::ranges::find(levels, selectedLevel->id, &CommunityLevel::id);
    if (row == levels.end()) {
        return std::nullopt;
    }
    return static_cast<int>(row - levels.begin());
}

void selectCommunityRow(int row) {
    const std::vector<CommunityLevel>& levels = library().levels();
    if (row >= static_cast<int>(levels.size())) {
        const SearchState state = library().searchState();
        if (state == SearchState::Failed || state == SearchState::HasMore) {
            library().loadMore();
        }
        return;
    }
    select(levels.at(row));
    playPreview();
    showCommunityCard();
}

}
