#include "community_page.hpp"

#include "accessible_run.hpp"
#include "account.hpp"
#include "community_library.hpp"
#include "ghost_race.hpp"
#include "importer.hpp"
#include "level_boards.hpp"
#include "level_player.hpp"
#include "menu_widgets.hpp"
#include "paths.hpp"
#include "playlist_card.hpp"
#include "playlist_library.hpp"
#include "race_page.hpp"
#include "raced_play.hpp"
#include "song_preview.hpp"
#include "weekly_challenge.hpp"

#include "bsml/shared/BSML-Lite.hpp"

#include "TMPro/TextAlignmentOptions.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <functional>
#include <iterator>
#include <ranges>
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

constexpr Box scoresBox{60, 26.5f, 18, 7};
constexpr Box belowScoresBox{60, 18.5f, 18, 7};
// The two buttons of a challenge's entry, in place of the single one.
constexpr Box entryActionBox{21.5f, -25.5f, 30, 10};
constexpr Box voteBox{53, -25.5f, 29, 9};
// Below the list of a challenge's entries.
constexpr Box hintBox{37, -33, 64, 5.5f};
constexpr Box creditBox{37, -37, 64, 5.5f};

constexpr Box boardTitleBox{37, 27, 62, 9};
constexpr Box boardStateBox{37, 20.5f, 62, 8};
constexpr Box firstPlayerBox{21, 14, 30, 7};
constexpr Box firstScoreBox{53, 14, 32, 7};
constexpr Box scopeBox{37, -27.5f, 46, 5.5f};
constexpr Box backBox{37, -34.5f, 26, 6.5f};
constexpr float placeHeight = 4.5f;
// The last line is the player's own.
constexpr std::size_t placeLines = 9;

constexpr float creditFontSize = 3.2f;
constexpr float voteFontSize = 5;

struct PlaceLine {
    UnityW<HMUI::CurvedTextMeshPro> playerText;
    UnityW<HMUI::CurvedTextMeshPro> scoreText;
};

struct Card {
    UnityW<UnityEngine::GameObject> part;
    UnityW<UnityEngine::GameObject> levelPart;
    UnityW<UnityEngine::GameObject> scoresPart;
    UnityW<UnityEngine::GameObject> boardPart;
    UnityW<UnityEngine::GameObject> racePart;
    UnityW<HMUI::CurvedTextMeshPro> opponentText;
    UnityW<UnityEngine::GameObject> choicePart;
    UnityW<UnityEngine::GameObject> downloadPart;

    UnityW<HMUI::ImageView> cover;
    UnityW<HMUI::CurvedTextMeshPro> titleText;
    UnityW<HMUI::CurvedTextMeshPro> artistText;
    UnityW<HMUI::CurvedTextMeshPro> mapperText;
    UnityW<HMUI::CurvedTextMeshPro> licenceText;
    UnityW<UnityEngine::UI::Button> voteButton;

    UnityW<UnityEngine::GameObject> backPart;

    UnityW<UnityEngine::GameObject> challengePart;
    CardHeader challengeHeader;
    CardList entryList;
    UnityW<HMUI::CurvedTextMeshPro> hintText;
    UnityW<HMUI::CurvedTextMeshPro> creditText;

    UnityW<HMUI::TextSegmentedControl> difficultySegments;
    UnityW<UnityEngine::UI::Button> playButton;
    UnityW<UnityEngine::UI::Button> downloadButton;
    UnityW<HMUI::CurvedTextMeshPro> statusText;

    UnityW<HMUI::CurvedTextMeshPro> stepText;
    ProgressBar progressBar;

    UnityW<HMUI::CurvedTextMeshPro> boardTitleText;
    UnityW<HMUI::CurvedTextMeshPro> boardStateText;
    UnityW<HMUI::TextSegmentedControl> scopeSegments;
    std::array<PlaceLine, placeLines> placeLines;
};

Card card;
// Stays selected when another search does not find it.
std::optional<CommunityLevel> selectedLevel;
// Among the selected level's own.
std::size_t selectedDifficulty = 0;
// What holds levels and is selected in the list.
enum class Collection { None, Challenge, Playlist };
Collection openCollection = Collection::None;
// Of an open playlist.
std::string openPlaylistId;
// Whether the card shows the open collection or one of its levels.
bool isCollectionShown = false;
// Until then the challenge is selected as soon as it is there.
bool hasPlayerChosen = false;
std::string notice;
// What takes the level's place on the card.
enum class CardView { Level, Board, Race };
CardView view = CardView::Level;
// Chosen with the leaderboard and kept for the next one.
bool isBoardAmongFriends = false;

enum class RowKind { Challenge, Playlist, Level, Search };

struct Row {
    RowKind kind = RowKind::Level;
    std::string playlistId;
    // Of a level's row; of a playlist's the one whose cover it has.
    CommunityLevel level;
};

std::vector<Row> listedRows;

CommunityLibrary& library() {
    return CommunityLibrary::instance();
}

const CommunityDifficulty& chosenDifficulty() {
    return selectedLevel->difficulties.at(selectedDifficulty);
}

std::string_view segmentName(const CommunityDifficulty& entry) {
    return difficultyLabel(entry.difficulty);
}

void showDifficulties() {
    std::vector<std::string_view> names;
    std::ranges::transform(selectedLevel->difficulties, std::back_inserter(names), segmentName);
    setSegments(card.difficultySegments, names, static_cast<int>(selectedDifficulty));
}

void select(const CommunityLevel& level) {
    selectedLevel = level;
    isCollectionShown = false;
    selectedDifficulty = closestDifficulty(level, Importer::instance().chosenSettings().difficulty);
    notice.clear();
    view = CardView::Level;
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

// Null while there is none or a search is shown.
const Challenge* shownChallenge() {
    const std::optional<Challenge>& challenge = WeeklyChallenge::instance().challenge();
    if (!challenge || !library().searchedWords().empty()) {
        return nullptr;
    }
    return &*challenge;
}

std::chrono::sys_seconds currentTime() {
    return std::chrono::floor<std::chrono::seconds>(std::chrono::system_clock::now());
}

std::string entryDetail(const ChallengeEntry& entry) {
    std::string state;
    if (library().isDownloading(entry.level)) {
        state = "Downloading - ";
    }
    if (library().isInstalled(entry.level)) {
        state = "Downloaded - ";
    }
    const std::string result = entryText(entry);
    if (!result.empty()) {
        state += result + " - ";
    }
    return state + entry.level.mapper;
}

// Null unless one is open.
const Playlist* openPlaylist() {
    if (openCollection != Collection::Playlist) {
        return nullptr;
    }
    return PlaylistLibrary::instance().find(openPlaylistId);
}

void open(Collection collection) {
    openCollection = collection;
    isCollectionShown = collection != Collection::None;
    view = CardView::Level;
}

bool isOpenCollectionListed() {
    switch (openCollection) {
        case Collection::Challenge:
            return shownChallenge() != nullptr;
        case Collection::Playlist:
            return openPlaylist() && library().searchedWords().empty();
        case Collection::None:
            break;
    }
    return true;
}

void chooseSelection() {
    if (!isOpenCollectionListed()) {
        open(Collection::None);
    }
    if (!hasPlayerChosen && shownChallenge()) {
        open(Collection::Challenge);
    }
    if (openCollection == Collection::None && !selectedLevel && !library().levels().empty()) {
        select(library().levels().front());
    }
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
    hasPlayerChosen = true;
    notice.clear();
    playAgainstGhost(*selectedLevel, chosenDifficulty().difficulty, showNotice);
}

void chooseDifficulty(int index) {
    if (!selectedLevel || index < 0 || index >= static_cast<int>(selectedLevel->difficulties.size())) {
        return;
    }
    hasPlayerChosen = true;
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
    if (board->places.empty() && isBoardAmongFriends) {
        return difficulty + ", no scores among friends";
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
    card.scopeSegments->get_gameObject()->SetActive(Account::instance().isSignedIn());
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

void loadBoard() {
    const bool isAmongFriends = isBoardAmongFriends && Account::instance().isSignedIn();
    LevelBoards::instance().load(*selectedLevel, chosenDifficulty().difficulty, isAmongFriends);
    showCommunityCard();
}

void openBoard() {
    hasPlayerChosen = true;
    view = CardView::Board;
    loadBoard();
}

void chooseScope(int index) {
    isBoardAmongFriends = index == 1;
    if (selectedLevel) {
        loadBoard();
    }
}

void closeView() {
    view = CardView::Level;
    showCommunityCard();
}

void openRace() {
    hasPlayerChosen = true;
    view = CardView::Race;
    notice.clear();
    openRacePage(*selectedLevel, chosenDifficulty().difficulty, closeView);
    showCommunityCard();
}

bool isCardShown() {
    return card.part && card.part->get_activeSelf();
}

void showBoardChange() {
    if (view == CardView::Board && isCardShown()) {
        showCommunityCard();
    }
}

void showVoteButton() {
    const WeeklyChallenge& challenge = WeeklyChallenge::instance();
    const bool isOffered = openCollection == Collection::Challenge && challenge.canVoteFor(selectedLevel->id);
    card.voteButton->get_gameObject()->SetActive(isOffered);
    if (!isOffered) {
        place(card.playButton, actionBox);
        place(card.downloadButton, actionBox);
        return;
    }
    place(card.playButton, entryActionBox);
    place(card.downloadButton, entryActionBox);
    std::string label = "Vote";
    if (challenge.isVotedFor(selectedLevel->id)) {
        label = "Voted";
    }
    BSML::Lite::SetButtonText(card.voteButton, label);
}

// The refusal belongs to the level that was voted for.
void voteForSelectedLevel() {
    notice.clear();
    const std::string levelId = selectedLevel->id;
    WeeklyChallenge::instance().vote(levelId, [levelId](const std::string& refusal) {
        if (selectedLevel && selectedLevel->id == levelId) {
            showNotice(refusal);
        }
    });
}

std::vector<CardRow> entryRows(const Challenge& challenge) {
    std::vector<CardRow> rows;
    for (const ChallengeEntry& entry : challenge.entries) {
        rows.push_back({.title = entry.level.title, .detail = entryDetail(entry), .cover = library().cover(entry.level)});
    }
    return rows;
}

std::string challengeCredit(const Challenge& challenge) {
    const std::string licence = licenceText({.songLicence = challenge.songLicence});
    if (licence.empty()) {
        return entriesText(challenge);
    }
    return entriesText(challenge) + " - " + licence;
}

void showChallenge(const Challenge& challenge) {
    card.challengeHeader.show(paths::defaultCover, challenge.title, songText(challenge), phaseText(challenge, currentTime()));
    card.entryList.show(challenge.title, entryRows(challenge));
    card.hintText->set_text(challengeHint(challenge, Account::instance().isSignedIn()));
    card.creditText->set_text(challengeCredit(challenge));
}

// Takes the place of a level's card.
void showEmptyCard() {
    card.scoresPart->SetActive(false);
    card.backPart->SetActive(false);
    card.racePart->SetActive(false);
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
    card.backPart->SetActive(openCollection != Collection::None);
    showVoteButton();

    const bool isDownloading = library().isDownloading(level);
    const bool isInstalled = library().isInstalled(level);
    card.downloadPart->SetActive(isDownloading);
    card.choicePart->SetActive(!isDownloading);
    card.playButton->get_gameObject()->SetActive(isInstalled);
    card.downloadButton->get_gameObject()->SetActive(!isInstalled);
    card.statusText->set_text(statusText());
    card.racePart->SetActive(true);
    card.opponentText->set_text(opponentText(level, chosenDifficulty().difficulty));
}

void downloadSelectedLevel() {
    hasPlayerChosen = true;
    library().download(*selectedLevel);
}

void addChoicePart(UnityEngine::Transform* root) {
    card.choicePart = addPart(root, "AutoChartCommunityChoice");
    UnityEngine::Transform* part = card.choicePart->get_transform();
    card.difficultySegments = addSegments(part, {"Easy"}, 0, difficultyBox, chooseDifficulty);
    card.playButton = addMainButton(part, "Play", playSelectedLevel);
    card.downloadButton = addMainButton(part, "Download", downloadSelectedLevel);
    card.voteButton = addSmallButton(part, "Vote", voteBox, voteForSelectedLevel);
    BSML::Lite::SetButtonTextSize(card.voteButton, voteFontSize);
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
    card.scopeSegments = addSegments(part, {"Everyone", "Friends"}, static_cast<int>(isBoardAmongFriends), scopeBox, chooseScope);
    addSmallButton(part, "Back", backBox, closeView);
    LevelBoards::instance().onChanged = showBoardChange;
}

void addRaceButton(UnityEngine::Transform* root) {
    card.racePart = addPart(root, "AutoChartCommunityRaceButton");
    UnityEngine::Transform* part = card.racePart->get_transform();
    addSmallButton(part, "Race", cardRaceBox, openRace);
    card.opponentText = addText(part, creditFontSize, cardOpponentBox, mutedColor);
    card.opponentText->set_richText(false);
}

void showOpenedLevel(const CommunityLevel& level) {
    select(level);
    playPreview();
    showCommunityCard();
}

void showEntry(int index) {
    const Challenge* challenge = shownChallenge();
    if (!challenge || index < 0 || index >= static_cast<int>(challenge->entries.size())) {
        return;
    }
    hasPlayerChosen = true;
    showOpenedLevel(challenge->entries[index].level);
}

void showPlaylistLevel(int index) {
    const Playlist* playlist = openPlaylist();
    if (!playlist || index < 0 || index >= static_cast<int>(playlist->levels.size())) {
        return;
    }
    showOpenedLevel(playlist->levels[index]);
}

void showCollection() {
    isCollectionShown = true;
    SongPreview::instance().stop();
    showCommunityCard();
}

void addChallengePart(UnityEngine::Transform* root) {
    card.challengePart = addPart(root, "AutoChartCommunityChallenge");
    UnityEngine::Transform* part = card.challengePart->get_transform();
    card.challengeHeader.build(part);
    card.entryList.build(part, showEntry);
    card.hintText = addText(part, creditFontSize, hintBox, activeColor);
    card.creditText = addText(part, creditFontSize, creditBox, mutedColor);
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
    addRaceButton(part);
    card.backPart = addPart(part, "AutoChartCommunityBack");
    addSmallButton(card.backPart->get_transform(), "Back", belowScoresBox, showCollection);
    addChoicePart(part);
    addDownloadPart(part);
}

using Rows = ListW<BSML::CustomCellInfo*>;

PlaylistLibrary& playlistLibrary() {
    return PlaylistLibrary::instance();
}

void openCollectionRow(Collection collection, const std::string& playlistId) {
    openPlaylistId = playlistId;
    open(collection);
    SongPreview::instance().stop();
    showCommunityCard();
}

void continueSearch() {
    const SearchState state = library().searchState();
    if (state == SearchState::Failed || state == SearchState::HasMore) {
        library().loadMore();
    }
}

UnityEngine::Sprite* playlistCover(const Playlist& playlist) {
    if (playlist.levels.empty()) {
        return loadSprite(paths::defaultCover);
    }
    return loadSprite(library().cover(playlist.levels.front()));
}

void addPlaylistRow(Rows& rows, const Playlist& playlist) {
    Row row{.kind = RowKind::Playlist, .playlistId = playlist.id};
    if (!playlist.levels.empty()) {
        row.level = playlist.levels.front();
    }
    listedRows.push_back(std::move(row));
    const std::string detail = "Playlist - " + levelCountText(playlist.levels.size());
    rows->Add(BSML::CustomCellInfo::construct(playlist.title, detail, playlistCover(playlist)));
}

void addLevelRow(Rows& rows, const CommunityLevel& level) {
    listedRows.push_back({.kind = RowKind::Level, .level = level});
    rows->Add(BSML::CustomCellInfo::construct(level.title, rowDetail(level), loadSprite(library().cover(level))));
}

void addChallengeRow(Rows& rows, const Challenge& challenge) {
    listedRows.push_back({.kind = RowKind::Challenge});
    const std::string detail = phaseText(challenge, currentTime());
    rows->Add(BSML::CustomCellInfo::construct("Weekly challenge", detail, loadSprite(paths::defaultCover)));
}

// The challenge comes first, then the playlists. Both are left out while the player searches.
void addRows(Rows& rows) {
    if (const Challenge* challenge = shownChallenge()) {
        addChallengeRow(rows, *challenge);
    }
    if (library().searchedWords().empty()) {
        std::ranges::for_each(playlistLibrary().playlists(), [&rows](const Playlist& playlist) { addPlaylistRow(rows, playlist); });
    }
    for (const CommunityLevel& level : library().levels()) {
        addLevelRow(rows, level);
    }
    if (BSML::CustomCellInfo* row = searchRow()) {
        listedRows.push_back({.kind = RowKind::Search});
        rows->Add(row);
    }
}

// The ones on the card come first.
std::vector<CommunityLevel> visibleLevels() {
    std::vector<CommunityLevel> levels;
    if (const Playlist* playlist = openPlaylist()) {
        levels = playlist->levels;
    }
    if (const Challenge* challenge = shownChallenge(); challenge && openCollection == Collection::Challenge) {
        std::ranges::transform(challenge->entries, std::back_inserter(levels), &ChallengeEntry::level);
    }
    std::ranges::transform(listedRows, std::back_inserter(levels), &Row::level);
    return levels;
}

std::vector<CardRow> playlistRows(const Playlist& playlist) {
    std::vector<CardRow> rows;
    for (const CommunityLevel& level : playlist.levels) {
        const std::string number = std::to_string(rows.size() + 1);
        rows.push_back({.title = number + ". " + level.title, .detail = rowDetail(level), .cover = library().cover(level)});
    }
    return rows;
}

std::optional<int> firstRow(const std::function<bool(const Row&)>& matches) {
    const auto row = std::ranges::find_if(listedRows, matches);
    if (row == listedRows.end()) {
        return std::nullopt;
    }
    return static_cast<int>(row - listedRows.begin());
}

}

void buildCommunityCard(UnityEngine::Transform* root) {
    card.part = addPart(root, "AutoChartCommunity");
    UnityEngine::Transform* part = card.part->get_transform();
    addLevelPart(part);
    addChallengePart(part);
    addBoardPart(part);
    buildPlaylistCard(part, showPlaylistLevel);
    if (selectedLevel) {
        showDifficulties();
    }
    card.part->SetActive(false);
}

void showCommunityCard() {
    card.part->SetActive(true);
    const Playlist* playlist = openPlaylist();
    const Challenge* challenge = shownChallenge();
    const bool isPlaylistShown = isCollectionShown && playlist;
    const bool isChallengeShown = isCollectionShown && openCollection == Collection::Challenge && challenge;
    const bool isLevelShown = selectedLevel && !isPlaylistShown && !isChallengeShown;
    const bool isBoardShown = view == CardView::Board && isLevelShown;
    const bool isRaceShown = view == CardView::Race && isLevelShown;
    card.levelPart->SetActive(!isPlaylistShown && !isChallengeShown && !isBoardShown && !isRaceShown);
    card.challengePart->SetActive(isChallengeShown);
    card.boardPart->SetActive(isBoardShown);
    setRacePageShown(isRaceShown);
    if (isPlaylistShown) {
        showPlaylistCard(*playlist, playlistRows(*playlist));
        return;
    }
    hidePlaylistCard();
    if (isChallengeShown) {
        showChallenge(*challenge);
        return;
    }
    if (!selectedLevel) {
        showEmptyCard();
        return;
    }
    if (isBoardShown) {
        showBoard();
        return;
    }
    if (isRaceShown) {
        showRacePage();
        return;
    }
    showLevel(*selectedLevel);
}

void openSentDare(const SentDare& sent) {
    // Neither a playlist nor the challenge may take the dared level's place.
    hasPlayerChosen = true;
    open(Collection::None);
    library().rememberIfInstalled(sent.level);
    select(sent.level);
    selectedDifficulty = closestDifficulty(sent.level, sent.difficulty);
    showDifficulties();
    notice = sent.opponent.playerName + " dares you: " + std::to_string(sent.opponent.scoreToBeat.value_or(0));
    library().download(sent.level);
    GhostRace::instance().choose(sent.level, sent.difficulty, sent.opponent);
}

void showCommunityRaceChange() {
    const std::string& failure = GhostRace::instance().failure();
    if (!isCardShown()) {
        return;
    }
    if (view != CardView::Race && !failure.empty()) {
        notice = failure;
    }
    showCommunityCard();
}

void hideCommunityCard() {
    if (isCardShown()) {
        setRacePageShown(false);
    }
    card.part->SetActive(false);
}

void clearCommunityNotice() {
    notice.clear();
}

void animateCommunityCard() {
    if (isCollectionShown && openPlaylist()) {
        animatePlaylistCard();
        return;
    }
    if (!selectedLevel || !library().isDownloading(*selectedLevel)) {
        return;
    }
    const double progress = library().downloadProgress(*selectedLevel);
    card.progressBar.show(static_cast<float>(progress));
    card.stepText->set_text("Downloading, " + std::to_string(std::lround(progress * 100)) + "%");
}

ListW<BSML::CustomCellInfo*> communityRows() {
    chooseSelection();
    listedRows.clear();
    auto rows = Rows::New();
    addRows(rows);
    library().showCovers(visibleLevels());
    return rows;
}

std::optional<int> selectedCommunityRow() {
    if (openCollection == Collection::Playlist) {
        return firstRow([](const Row& row) { return row.playlistId == openPlaylistId && row.kind == RowKind::Playlist; });
    }
    if (openCollection == Collection::Challenge) {
        return firstRow([](const Row& row) { return row.kind == RowKind::Challenge; });
    }
    if (!selectedLevel) {
        return std::nullopt;
    }
    return firstRow([](const Row& row) { return row.kind == RowKind::Level && row.level.id == selectedLevel->id; });
}

void selectCommunityRow(int index) {
    if (index < 0 || index >= static_cast<int>(listedRows.size())) {
        return;
    }
    // Opening can replace listedRows. NOLINTNEXTLINE(performance-unnecessary-copy-initialization)
    const Row row = listedRows.at(index);
    if (row.kind == RowKind::Search) {
        continueSearch();
        return;
    }
    hasPlayerChosen = true;
    if (row.kind == RowKind::Challenge) {
        openCollectionRow(Collection::Challenge, "");
        return;
    }
    if (row.kind == RowKind::Playlist) {
        openCollectionRow(Collection::Playlist, row.playlistId);
        return;
    }
    open(Collection::None);
    showOpenedLevel(row.level);
}

}
