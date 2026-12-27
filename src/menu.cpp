#include "menu.hpp"

#include "account.hpp"
#include "account_page.hpp"
#include "autochart/chart.hpp"
#include "autochart/generation_text.hpp"
#include "autochart/song_library.hpp"
#include "background_work.hpp"
#include "community_library.hpp"
#include "community_page.hpp"
#include "decoded_songs.hpp"
#include "importer.hpp"
#include "job_runner.hpp"
#include "level_options.hpp"
#include "level_player.hpp"
#include "main.hpp"
#include "menu_screens.hpp"
#include "menu_widgets.hpp"
#include "paths.hpp"
#include "saber_library.hpp"
#include "saber_page.hpp"
#include "saber_pictures.hpp"
#include "song_covers.hpp"
#include "song_preview.hpp"

#include "bsml/shared/BSML-Lite.hpp"
#include "bsml/shared/BSML.hpp"
#include "bsml/shared/BSML/MainThreadScheduler.hpp"
#include "bsml/shared/Helpers/creation.hpp"

#include "HMUI/InputFieldView.hpp"
#include "HMUI/TableView.hpp"
#include "HMUI/ViewController.hpp"
#include "UnityEngine/Time.hpp"
#include "custom-types/shared/register.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <optional>
#include <string>
#include <vector>

namespace autochart {
namespace {

constexpr Box searchBox{-37, 28, 66, 8};
constexpr Box filterBox{-37, 19.5f, 66, 6};
constexpr Box listBox{-37, -12, 66, 56};

constexpr Box statusBox{37, -9.5f, 62, 8};
constexpr Box difficultyBox{37, -16, 62, 6.5f};

constexpr Box clockBox{37, -11, 62, 20};
constexpr Box stepBox{37, -18.5f, 62, 8};
constexpr Box progressBox{37, -24, 56, 1.8f};
constexpr Box cancelBox{37, -32, 26, 7};

// The panel to the left, with the account and the options.
constexpr Box sidePanelBox{0, -1, 96, 82};

constexpr float filterFontSize = 3;
constexpr float readyFontSize = 4.6f;

// The share of the remaining way that the progress bar moves in a second is about 1 - e^-6.
constexpr float progressSpeed = 6;
constexpr float pulseSeconds = 0.6f;
constexpr float pulseSize = 0.14f;

// The last ones show the site's levels, and sabers, in place of the headset's songs.
enum class SongFilter { All, Playable, NotPlayed, Community, Sabers };

struct Panel {
    UnityW<HMUI::ViewController> viewController;
    UnityW<BSML::CustomListTableData> songList;

    // The card's parts that are shown and hidden together.
    UnityW<UnityEngine::GameObject> songPart;
    UnityW<UnityEngine::GameObject> choicePart;
    UnityW<UnityEngine::GameObject> progressPart;

    UnityW<HMUI::ImageView> cover;
    UnityW<HMUI::CurvedTextMeshPro> titleText;
    UnityW<HMUI::CurvedTextMeshPro> artistText;

    UnityW<HMUI::CurvedTextMeshPro> statusText;
    UnityW<UnityEngine::UI::Button> playButton;
    UnityW<UnityEngine::UI::Button> generateButton;

    UnityW<HMUI::CurvedTextMeshPro> clockText;
    UnityW<HMUI::CurvedTextMeshPro> stepText;
    ProgressBar progressBar;
};

Panel panel;
std::string searchText;
SongFilter songFilter = SongFilter::All;
// The songs in the list, by row.
std::vector<std::filesystem::path> listedSongs;
std::filesystem::path selectedSong;
// Shown for the selected song in place of its state.
std::string notice;

// The song whose progress the card shows; empty if it shows none.
std::filesystem::path watchedSong;
float shownProgress = 0;
float pulseSecondsLeft = 0;
bool isAnimating = false;

bool isCommunityOpen() {
    return songFilter == SongFilter::Community;
}

bool areSabersOpen() {
    return songFilter == SongFilter::Sabers;
}

// Null if the song is not on the headset.
const ImportEntry* selectedEntry() {
    const std::vector<ImportEntry>& entries = Importer::instance().entries();
    const auto found = std::ranges::find(entries, selectedSong, &ImportEntry::song);
    if (found == entries.end()) {
        return nullptr;
    }
    return &*found;
}

bool isSearched(const ImportEntry& entry) {
    if (isAccountOnly(entry)) {
        const SongTitle title = entryTitle(entry);
        return missingWords(title.artist + " " + title.title, searchText) == 0;
    }
    return matchesSearch(entry.song, searchText);
}

bool wasEntryPlayed(const ImportEntry& entry) {
    const Importer& importer = Importer::instance();
    return wasPlayed(importer.levelFolder(entry.song), importer.difficulty(entry));
}

bool isListed(const ImportEntry& entry) {
    if (!isSearched(entry)) {
        return false;
    }
    switch (songFilter) {
        case SongFilter::All:
            return true;
        case SongFilter::Playable:
            return entry.state == ImportState::Ready;
        case SongFilter::NotPlayed:
            return entry.state == ImportState::Ready && !wasEntryPlayed(entry);
        case SongFilter::Community:
        case SongFilter::Sabers:
            return false;
    }
}

UnityEngine::Sprite* entryCover(const ImportEntry& entry) {
    if (!isAccountOnly(entry)) {
        return loadSprite(SongCovers::instance().of(entry.song));
    }
    if (entry.accountLevel->cover.empty()) {
        return loadSprite(paths::defaultCover);
    }
    return loadSprite(entry.accountLevel->cover);
}

// Empty for songs that can be played. The list's rows do not know rich text.
std::string rowState(const ImportEntry& entry) {
    if (Importer::instance().isGenerating(entry.song)) {
        return "Generating";
    }
    switch (entry.state) {
        case ImportState::Waiting:
        case ImportState::Importing:
            return "Queued";
        case ImportState::Failed:
            return "Not generated";
        case ImportState::Removed:
            return "Level deleted";
        case ImportState::Ready:
            break;
    }
    if (entry.accountLevel) {
        return "From your account";
    }
    return "";
}

// The state comes first because long artist names are cut off.
std::string rowDetail(const ImportEntry& entry) {
    const std::string artist = entryTitle(entry).artist;
    const std::string state = rowState(entry);
    if (artist.empty() || state.empty()) {
        return state + artist;
    }
    return state + " - " + artist;
}

std::string generateAction(ImportState state) {
    if (state == ImportState::Failed) {
        return "Try again";
    }
    if (state == ImportState::Removed) {
        return "Generate again";
    }
    return "Generate";
}

std::string waitingText() {
    const std::string obstacle = Importer::instance().obstacle();
    if (!obstacle.empty()) {
        return obstacle;
    }
    return "No level yet";
}

// Names the difficulty if a level from the account lacks the chosen one.
std::string readyStateText(const ImportEntry& entry) {
    const Importer& importer = Importer::instance();
    const Difficulty difficulty = importer.difficulty(entry);
    std::string text = scoreText(importer.levelFolder(entry.song), difficulty);
    if (difficulty != importer.difficulty()) {
        return std::string(difficultyName(difficulty)) + ": " + text;
    }
    return text;
}

std::string stateText(const ImportEntry& entry) {
    switch (entry.state) {
        case ImportState::Waiting:
        case ImportState::Importing:
            return waitingText();
        case ImportState::Failed:
            return entry.failure;
        case ImportState::Removed:
            return "You deleted this level";
        case ImportState::Ready:
            return readyStateText(entry);
    }
}

void showParts(bool isWatching) {
    panel.songPart->SetActive(true);
    panel.progressPart->SetActive(isWatching);
    panel.choicePart->SetActive(!isWatching);
}

void showStatusText(const std::string& text, float fontSize, UnityEngine::Color color) {
    panel.statusText->set_text(text);
    panel.statusText->set_fontSize(fontSize);
    panel.statusText->set_color(color);
}

// A notice comes first, then how long a new level took, until it is played.
void showStatus(const ImportEntry& entry) {
    if (!notice.empty()) {
        showStatusText(notice, statusFontSize, mutedColor);
        return;
    }
    const Importer& importer = Importer::instance();
    const std::optional<GenerationSummary> summary = importer.summary(entry.song);
    const bool isNew = entry.state == ImportState::Ready && !wasEntryPlayed(entry);
    if (summary && isNew) {
        showStatusText(readyText(*summary), readyFontSize, cyanColor);
        return;
    }
    showStatusText(stateText(entry), statusFontSize, mutedColor);
}

// Starts from an empty bar for another song, and celebrates when the watched one is ready.
void watchProgress(const ImportEntry& entry, bool isGenerating) {
    if (isGenerating && watchedSong != entry.song) {
        watchedSong = entry.song;
        shownProgress = 0;
        panel.progressBar.show(0);
    }
    if (isGenerating) {
        return;
    }
    if (watchedSong == entry.song && entry.state == ImportState::Ready) {
        pulseSecondsLeft = pulseSeconds;
    }
    watchedSong.clear();
}

void showSong(const ImportEntry& entry) {
    const SongTitle title = entryTitle(entry);
    panel.titleText->set_text(title.title);
    panel.artistText->set_text(title.artist);
    panel.cover->set_sprite(entryCover(entry));

    const bool isGenerating = Importer::instance().isGenerating(entry.song);
    watchProgress(entry, isGenerating);
    showParts(isGenerating);
    // The game may still be loading the level of a watched song.
    if (isGenerating) {
        return;
    }
    const bool isReady = entry.state == ImportState::Ready;
    panel.playButton->get_gameObject()->SetActive(isReady);
    panel.generateButton->get_gameObject()->SetActive(!isReady);
    BSML::Lite::SetButtonText(panel.generateButton, generateAction(entry.state));
    showStatus(entry);
}

// Takes the place of a song's card.
void showEmptyCard() {
    watchedSong.clear();
    showParts(false);
    panel.titleText->set_text("No songs yet");
    panel.artistText->set_text("Copy audio files to the headset's Music folder");
    panel.cover->set_sprite(loadSprite(paths::defaultCover));
    panel.playButton->get_gameObject()->SetActive(false);
    panel.generateButton->get_gameObject()->SetActive(false);
    showStatusText("", statusFontSize, mutedColor);
}

void hideSongCard() {
    panel.songPart->SetActive(false);
    panel.progressPart->SetActive(false);
    panel.choicePart->SetActive(false);
}

void showCard() {
    if (areSabersOpen()) {
        hideSongCard();
        hideCommunityCard();
        showSaberCard();
        return;
    }
    hideSaberCard();
    if (isCommunityOpen()) {
        hideSongCard();
        showCommunityCard();
        return;
    }
    hideCommunityCard();
    if (const ImportEntry* entry = selectedEntry()) {
        showSong(*entry);
        return;
    }
    showEmptyCard();
}

void animateProgress() {
    const JobStatus status = JobRunner::instance().status();
    const ImportEntry* entry = selectedEntry();
    std::string step = "Getting ready";
    float target = 0;
    if (entry && entry->state == ImportState::Importing && status.isRunning) {
        step = status.text;
        target = static_cast<float>(status.fraction);
    }
    if (entry && entry->state == ImportState::Ready) {
        step = "Loading the level";
        target = 1;
    }
    shownProgress += (target - shownProgress) * std::min(1.0f, progressSpeed * UnityEngine::Time::get_deltaTime());
    panel.progressBar.show(shownProgress);
    panel.stepText->set_text(step);
    panel.clockText->set_text(secondsText(Importer::instance().generatingSeconds(watchedSong)));
}

// The cover swells and settles once.
void animatePulse() {
    pulseSecondsLeft = std::max(0.0f, pulseSecondsLeft - UnityEngine::Time::get_deltaTime());
    const float size = 1 + pulseSize * std::sin(std::numbers::pi_v<float> * pulseSecondsLeft / pulseSeconds);
    panel.cover->get_rectTransform()->set_localScale({size, size, 1});
}

void animateFrame() {
    animateAccountSection();
    if (isCommunityOpen()) {
        animateCommunityCard();
        return;
    }
    if (areSabersOpen()) {
        animateSaberCard();
        return;
    }
    if (!watchedSong.empty()) {
        animateProgress();
    }
    if (pulseSecondsLeft > 0) {
        animatePulse();
    }
}

// Runs every frame while the menu is open.
void animate() {
    if (isAnimating) {
        return;
    }
    isAnimating = true;
    BSML::MainThreadScheduler::ScheduleUntil(
        [] {
            if (!isMenuOpen()) {
                return true;
            }
            animateFrame();
            return false;
        },
        [] {
            isAnimating = false;
            DecodedSongs::instance().drop();
        });
}

// Selects the first song in the list if the selected one is no longer on the headset.
void chooseSelectedSong() {
    if (selectedEntry() || listedSongs.empty()) {
        return;
    }
    selectedSong = listedSongs.front();
    notice.clear();
}

using Rows = ListW<BSML::CustomCellInfo*>;

void addEntryRow(Rows& rows, const ImportEntry& entry) {
    listedSongs.push_back(entry.song);
    rows->Add(BSML::CustomCellInfo::construct(entryTitle(entry).title, rowDetail(entry), entryCover(entry)));
}

// Fills the list's rows. The selected song may be missing from them.
void updateRows() {
    listedSongs.clear();
    if (isCommunityOpen()) {
        panel.songList->data = communityRows();
        return;
    }
    if (areSabersOpen()) {
        panel.songList->data = saberRows();
        return;
    }
    auto rows = Rows::New();
    for (const ImportEntry& entry : Importer::instance().entries()) {
        if (isListed(entry)) {
            addEntryRow(rows, entry);
        }
    }
    panel.songList->data = rows;
    chooseSelectedSong();
}

std::optional<int> selectedSongRow() {
    const auto row = std::find(listedSongs.begin(), listedSongs.end(), selectedSong);
    if (row == listedSongs.end()) {
        return std::nullopt;
    }
    return static_cast<int>(row - listedSongs.begin());
}

std::optional<int> selectedRow() {
    if (isCommunityOpen()) {
        return selectedCommunityRow();
    }
    if (areSabersOpen()) {
        return selectedSaberRow();
    }
    return selectedSongRow();
}

void markSelectedRow() {
    const std::optional<int> row = selectedRow();
    if (!row) {
        panel.songList->tableView->ClearSelection();
        return;
    }
    panel.songList->tableView->SelectCellWithIdx(*row, false);
}

void showSongs() {
    updateRows();
    panel.songList->tableView->ReloadDataKeepingPosition();
    markSelectedRow();
}

void searchSite() {
    if (isCommunityOpen()) {
        CommunityLibrary::instance().search(searchText);
    }
    if (areSabersOpen()) {
        searchSabers(searchText);
    }
}

// Shows the search's or filter's songs from the top.
void showFilteredSongs() {
    searchSite();
    updateRows();
    panel.songList->tableView->ReloadData();
    markSelectedRow();
    showCard();
}

void showImports() {
    if (!isMenuOpen()) {
        return;
    }
    showSongs();
    showCard();
}

void showCommunityChange() {
    if (isCommunityOpen()) {
        showImports();
    }
}

void showSaberChange() {
    if (areSabersOpen()) {
        showImports();
    }
}

// The headset's songs may change at any time without the pages of the site needing it.
void showSongChange() {
    if (!isCommunityOpen() && !areSabersOpen()) {
        showImports();
    }
}

void prepareCovers() {
    std::vector<std::filesystem::path> songs;
    for (const ImportEntry& entry : Importer::instance().entries()) {
        if (!isAccountOnly(entry)) {
            songs.push_back(entry.song);
        }
    }
    SongCovers::instance().prepare(songs);
}

// The player may want a level for the song next.
void decodeAhead() {
    const ImportEntry* entry = selectedEntry();
    if (!entry || entry->state == ImportState::Ready || entry->state == ImportState::Importing) {
        DecodedSongs::instance().drop();
        return;
    }
    DecodedSongs::instance().prepare(entry->song);
}

void selectRow(int row) {
    if (isCommunityOpen()) {
        selectCommunityRow(row);
        return;
    }
    if (areSabersOpen()) {
        selectSaberRow(row);
        return;
    }
    if (row < 0 || row >= static_cast<int>(listedSongs.size())) {
        return;
    }
    selectedSong = listedSongs[row];
    notice.clear();
    SongPreview::instance().play(selectedSong);
    decodeAhead();
    showCard();
}

void showNotice(const std::string& text) {
    notice = text;
    if (panel.viewController) {
        showCard();
    }
}

void playSelectedSong() {
    const Importer& importer = Importer::instance();
    const ImportEntry* entry = selectedEntry();
    if (!entry) {
        return;
    }
    playLevel(importer.levelFolder(selectedSong), importer.difficulty(*entry), showNotice);
}

void generateSelectedSong() {
    notice.clear();
    Importer::instance().importNow(selectedSong);
}

void cancelSelectedSong() {
    const ImportEntry* entry = selectedEntry();
    if (entry && entry->state == ImportState::Importing) {
        Importer::instance().skipCurrent();
    }
}

void showAccountChange() {
    if (isMenuOpen()) {
        showAccountSection();
    }
}

void addSearch(UnityEngine::Transform* root) {
    const UnityEngine::Vector3 keyboardOffset{0, -36, 0};
    auto* field = BSML::Lite::CreateStringSetting(root, "Search", searchText, {searchBox.x, searchBox.y}, keyboardOffset, [](StringW text) {
        searchText = static_cast<std::string>(text);
        showFilteredSongs();
    });
    place(field->get_transform().cast<UnityEngine::RectTransform>(), searchBox);
}

void addFilter(UnityEngine::Transform* root) {
    const std::vector<std::string_view> names{"All", "Playable", "Not played", "Community", "Sabers"};
    auto* filter = addSegments(root, names, static_cast<int>(songFilter), filterBox, [](int index) {
        songFilter = static_cast<SongFilter>(index);
        showFilteredSongs();
    });
    // Five names are too wide at the usual size, which is only read when they are set.
    filter->_fontSize = filterFontSize;
    setSegments(filter, names, static_cast<int>(songFilter));
}

void addDifficulty(UnityEngine::Transform* root) {
    addSegments(root, {"Easy", "Normal", "Hard", "Expert", "Expert+"}, static_cast<int>(Importer::instance().difficulty()), difficultyBox,
                [](int index) {
                    notice.clear();
                    LevelSettings settings = Importer::instance().chosenSettings();
                    settings.difficulty = allDifficulties.at(index);
                    Importer::instance().setSettings(settings);
                });
}

void addSongList(UnityEngine::Transform* root) {
    panel.songList = BSML::Lite::CreateScrollableList(root, {listBox.width, listBox.height}, selectRow);
    // The list sits in a column with its page buttons.
    place(panel.songList->get_transform()->get_parent().cast<UnityEngine::RectTransform>(), listBox);
}

void addSongPart(UnityEngine::Transform* root) {
    panel.songPart = addPart(root, "AutoChartSong");
    UnityEngine::Transform* part = panel.songPart->get_transform();
    panel.cover = addImage(part, loadSprite(paths::defaultCover), coverBox, activeColor);
    panel.titleText = addText(part, titleFontSize, titleBox, activeColor);
    panel.artistText = addText(part, artistFontSize, artistBox, mutedColor);
}

void addChoicePart(UnityEngine::Transform* root) {
    panel.choicePart = addPart(root, "AutoChartChoice");
    UnityEngine::Transform* part = panel.choicePart->get_transform();
    panel.statusText = addText(part, statusFontSize, statusBox, mutedColor);
    addDifficulty(part);
    panel.playButton = addMainButton(part, "Play", playSelectedSong);
    panel.generateButton = addMainButton(part, "Generate", generateSelectedSong);
}

void addProgressPart(UnityEngine::Transform* root) {
    panel.progressPart = addPart(root, "AutoChartProgress");
    UnityEngine::Transform* part = panel.progressPart->get_transform();
    panel.clockText = addText(part, 9, clockBox, activeColor);
    panel.stepText = addText(part, 3.6f, stepBox, mutedColor);
    panel.progressBar = addProgressBar(part, progressBox);
    addSmallButton(part, "Cancel", cancelBox, cancelSelectedSong);
}

void buildPanel(HMUI::ViewController* viewController) {
    panel.viewController = viewController;
    UnityEngine::Transform* root = viewController->get_transform();
    addSearch(root);
    addFilter(root);
    addSongList(root);
    addBackground(root, cardBox);
    addSongPart(root);
    addChoicePart(root);
    addProgressPart(root);
    buildCommunityCard(root);
    buildSaberCard(root);
}

}

HMUI::ViewController* createSidePanel() {
    auto* viewController = BSML::Helpers::CreateViewController<HMUI::ViewController*>();
    UnityEngine::Transform* root = viewController->get_transform();
    addBackground(root, sidePanelBox);
    buildAccountSection(root);
    buildLevelOptions(root, [] { notice.clear(); });
    return viewController;
}

void activateMenu(HMUI::ViewController* viewController, bool firstActivation, bool addedToHierarchy) {
    logger.info("Menu opened, first activation: {}", firstActivation);
    if (firstActivation) {
        buildPanel(viewController);
        Importer::instance().onChanged = showSongChange;
        SongCovers::instance().onChanged = showSongChange;
        CommunityLibrary::instance().onChanged = showCommunityChange;
        SaberLibrary::instance().onChanged = showSaberChange;
        SaberPictures::instance().onTaken = showSaberChange;
        Account::instance().onChanged = showAccountChange;
    }
    // After a level the panel comes back without being added again, and the notice holds the result.
    if (addedToHierarchy) {
        notice.clear();
        clearCommunityNotice();
        searchSite();
    }
    Importer::instance().rescan();
    prepareCovers();
    showSongs();
    showCard();
    showAccountSection();
    animate();
    resumeBackgroundWork();
}

void registerMenu() {
    custom_types::Register::AutoRegister();
    BSML::Register::RegisterMainMenu<AutoChart::MenuFlowCoordinator*>("AutoChart", "Turn your music into levels");
}

bool isMenuOpen() {
    return panel.viewController && panel.viewController->get_isActiveAndEnabled();
}

}
