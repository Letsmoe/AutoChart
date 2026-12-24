#include "menu.hpp"

#include "autochart/song_library.hpp"
#include "background_work.hpp"
#include "importer.hpp"
#include "job_runner.hpp"
#include "level_player.hpp"
#include "main.hpp"
#include "online_library.hpp"
#include "paths.hpp"
#include "song_preview.hpp"

#include "bsml/shared/BSML-Lite.hpp"
#include "bsml/shared/BSML.hpp"
#include "bsml/shared/BSML/Components/Backgroundable.hpp"
#include "bsml/shared/BSML/Tags/TextSegmentedControlTag.hpp"
#include "bsml/shared/Helpers/utilities.hpp"
#include "custom-types/shared/delegate.hpp"

#include "HMUI/CurvedTextMeshPro.hpp"
#include "HMUI/ImageView.hpp"
#include "HMUI/InputFieldView.hpp"
#include "HMUI/SegmentedControl.hpp"
#include "HMUI/TableView.hpp"
#include "HMUI/TextSegmentedControl.hpp"
#include "HMUI/ViewController.hpp"
#include "TMPro/FontStyles.hpp"
#include "TMPro/TextAlignmentOptions.hpp"
#include "TMPro/TextOverflowModes.hpp"
#include "UnityEngine/Color.hpp"
#include "UnityEngine/GameObject.hpp"
#include "UnityEngine/HideFlags.hpp"
#include "UnityEngine/RectTransform.hpp"
#include "UnityEngine/Sprite.hpp"
#include "UnityEngine/Texture2D.hpp"
#include "UnityEngine/UI/Button.hpp"

#include <algorithm>
#include <array>
#include <map>
#include <string>
#include <string_view>
#include <vector>

namespace autochart {
namespace {

// Position of an element's centre relative to the panel's centre, and its size, in canvas units.
// The panel is about 160 wide; the title bar covers it above y = 34.
struct Box {
    float x;
    float y;
    float width;
    float height;
};

constexpr Box searchBox{-37, 28, 66, 8};
constexpr Box filterBox{-37, 19.5f, 66, 6};
constexpr Box listBox{-37, -12, 66, 56};
constexpr Box cardBox{37, -4, 68, 72};
constexpr Box coverBox{37, 21, 20, 20};
// Text with an ellipsis disappears when its box is lower than about twice the font size.
constexpr Box titleBox{37, 5, 60, 11};
constexpr Box artistBox{37, -1, 60, 8};
constexpr Box difficultyBox{37, -7.7f, 62, 6.5f};
// Divided among the switches.
constexpr Box switchesBox{37, -13.7f, 62, 5.5f};
constexpr Box previousStageBox{20, -19.9f, 6, 6};
constexpr Box stageBox{37, -19.9f, 26, 6.5f};
constexpr Box nextStageBox{54, -19.9f, 6, 6};
constexpr Box actionBox{37, -27, 36, 8};
constexpr Box statusBox{37, -33.5f, 60, 6.5f};
constexpr Box progressBox{37, -37.3f, 56, 1.2f};

constexpr UnityEngine::Color activeColor{1, 1, 1, 1};
constexpr UnityEngine::Color mutedColor{0.65f, 0.7f, 0.78f, 1};
constexpr UnityEngine::Color offColor{0.45f, 0.48f, 0.55f, 1};
constexpr UnityEngine::Color trackColor{1, 1, 1, 0.12f};
constexpr UnityEngine::Color fillColor{0, 0.75f, 1, 1};

// Online shows what YouTube Music finds, the others show songs on the headset.
enum class SongFilter { All, Playable, NotPlayed, Online };

struct Panel {
    UnityW<HMUI::ViewController> viewController;
    UnityW<BSML::CustomListTableData> songList;
    UnityW<HMUI::ImageView> cover;
    UnityW<HMUI::CurvedTextMeshPro> titleText;
    UnityW<HMUI::CurvedTextMeshPro> artistText;
    UnityW<HMUI::CurvedTextMeshPro> statusText;
    UnityW<UnityEngine::UI::Button> playButton;
    UnityW<UnityEngine::UI::Button> importButton;
    std::array<UnityW<BSML::ClickableText>, 5> switchTexts;
    UnityW<HMUI::CurvedTextMeshPro> stageText;
    UnityW<HMUI::ImageView> progressTrack;
    UnityW<HMUI::ImageView> progressFill;
};

Panel panel;
std::string searchText;
SongFilter songFilter = SongFilter::All;
// The songs in the list, by row.
std::vector<std::filesystem::path> listedSongs;
std::filesystem::path selectedSong;
// Shown for the selected song in place of its state.
std::string notice;

// Null if the song is not on the headset.
const ImportEntry* findEntry(const std::filesystem::path& song) {
    const std::vector<ImportEntry>& entries = Importer::instance().entries();
    const auto found = std::ranges::find(entries, song, &ImportEntry::song);
    if (found == entries.end()) {
        return nullptr;
    }
    return &*found;
}

const ImportEntry* selectedEntry() {
    return findEntry(selectedSong);
}

// The search result that is stored as the selected song once it is downloaded; null if there is none.
const OnlineSong* selectedOnlineSong() {
    const OnlineLibrary& library = OnlineLibrary::instance();
    const std::vector<OnlineSong>& results = library.results();
    const auto found = std::ranges::find_if(results, [&](const OnlineSong& song) { return library.songPath(song) == selectedSong; });
    if (found == results.end()) {
        return nullptr;
    }
    return &*found;
}

// Why the list of search results is empty; empty while it is not shown or has some.
std::string onlineMessage() {
    if (songFilter != SongFilter::Online) {
        return "";
    }
    return OnlineLibrary::instance().message();
}

bool isListed(const ImportEntry& entry) {
    if (!matchesSearch(entry.song, searchText)) {
        return false;
    }
    const Importer& importer = Importer::instance();
    switch (songFilter) {
        case SongFilter::All:
            return true;
        case SongFilter::Playable:
            return entry.state == ImportState::Ready;
        case SongFilter::NotPlayed:
            return entry.state == ImportState::Ready && !wasPlayed(importer.levelFolder(entry.song), importer.difficulty());
        case SongFilter::Online:
            return false;
    }
}

// Sprites are kept for as long as the game runs: the list is rebuilt often and decoding a cover is slow.
UnityEngine::Sprite* loadSprite(const std::filesystem::path& image) {
    static std::map<std::filesystem::path, safe_ptr<UnityEngine::Sprite*>> sprites;
    const auto known = sprites.find(image);
    if (known != sprites.end()) {
        return known->second.ptr();
    }
    UnityEngine::Sprite* sprite = BSML::Lite::FileToSprite(image.string());
    if (!sprite) {
        return nullptr;
    }
    sprite->set_hideFlags(UnityEngine::HideFlags::DontUnloadUnusedAsset);
    sprite->get_texture()->set_hideFlags(UnityEngine::HideFlags::DontUnloadUnusedAsset);
    sprites[image] = sprite;
    return sprite;
}

UnityEngine::Sprite* songCover(const ImportEntry& entry) {
    const std::filesystem::path cover = Importer::instance().levelFolder(entry.song) / "cover.jpg";
    std::error_code failure;
    if (entry.state == ImportState::Ready && std::filesystem::exists(cover, failure)) {
        return loadSprite(cover);
    }
    return loadSprite(paths::defaultCover);
}

UnityEngine::Sprite* onlineCover(const OnlineSong& song) {
    const std::filesystem::path cover = OnlineLibrary::instance().coverPath(song);
    std::error_code failure;
    if (!std::filesystem::exists(cover, failure)) {
        return loadSprite(paths::defaultCover);
    }
    return loadSprite(cover);
}

std::string artistText(const OnlineSong& song) {
    if (song.uploader.empty()) {
        return song.artist;
    }
    if (song.uploader == song.artist) {
        return "Video by " + song.uploader;
    }
    return song.artist + ", video by " + song.uploader;
}

std::string onlineRowDetail(const OnlineSong& song) {
    const Download* download = OnlineLibrary::instance().findDownload(song);
    if (!download) {
        return artistText(song);
    }
    switch (download->state) {
        case DownloadState::Waiting:
            return "Waiting";
        case DownloadState::Downloading:
            return "Downloading";
        case DownloadState::Failed:
            return "Not downloaded";
    }
}

std::string downloadAction(const OnlineSong& song) {
    const Download* download = OnlineLibrary::instance().findDownload(song);
    if (!download) {
        return "Get";
    }
    if (download->state == DownloadState::Failed) {
        return "Try again";
    }
    return "Cancel";
}

std::string durationText(int seconds) {
    if (seconds == 0) {
        return "";
    }
    return fmt::format("{}:{:02}", seconds / 60, seconds % 60);
}

std::string downloadText(const OnlineSong& song) {
    const Download* download = OnlineLibrary::instance().findDownload(song);
    const std::string previewMessage = SongPreview::instance().message();
    if (!download && !previewMessage.empty()) {
        return previewMessage;
    }
    if (!download) {
        return durationText(song.durationSeconds);
    }
    switch (download->state) {
        case DownloadState::Waiting:
            return "Waiting for its turn";
        case DownloadState::Downloading:
            return OnlineLibrary::instance().downloadStatus().text;
        case DownloadState::Failed:
            return download->failure;
    }
}

std::string rowDetail(const ImportEntry& entry) {
    switch (entry.state) {
        case ImportState::Waiting:
            return "Waiting";
        case ImportState::Importing:
            return "Importing";
        case ImportState::Failed:
            return "Not imported";
        case ImportState::Removed:
            return "Level deleted";
        case ImportState::Ready:
            return songTitle(entry.song).artist;
    }
}

std::string importAction(ImportState state) {
    switch (state) {
        case ImportState::Waiting:
            return "Import now";
        case ImportState::Importing:
            return "Skip";
        case ImportState::Failed:
            return "Try again";
        case ImportState::Removed:
            return "Import again";
        case ImportState::Ready:
            return "";
    }
}

std::string waitingText() {
    const std::string obstacle = Importer::instance().obstacle();
    if (!obstacle.empty()) {
        return obstacle;
    }
    return "Waiting for its turn";
}

std::string scoreText(const ImportEntry& entry) {
    const Importer& importer = Importer::instance();
    const std::filesystem::path level = importer.levelFolder(entry.song);
    if (const std::optional<BestScore> best = bestScore(level, importer.difficulty())) {
        return "Best score: " + std::to_string(best->score) + ", rank " + best->rank;
    }
    if (wasPlayed(level, importer.difficulty())) {
        return "Not cleared yet";
    }
    return "Not played yet";
}

std::string stateText(const ImportEntry& entry) {
    switch (entry.state) {
        case ImportState::Waiting:
            return waitingText();
        case ImportState::Importing:
            return JobRunner::instance().status().text;
        case ImportState::Failed:
            return entry.failure;
        case ImportState::Removed:
            return "You deleted this level";
        case ImportState::Ready:
            return scoreText(entry);
    }
}

// Containers from BSML stretch with their parent, which would add the parent's size to theirs.
void place(UnityEngine::RectTransform* element, const Box& box) {
    element->set_anchorMin({0.5f, 0.5f});
    element->set_anchorMax({0.5f, 0.5f});
    element->set_pivot({0.5f, 0.5f});
    element->set_anchoredPosition({box.x, box.y});
    element->set_sizeDelta({box.width, box.height});
}

void showProgress(const JobStatus& status) {
    panel.progressTrack->get_gameObject()->SetActive(status.isRunning);
    panel.progressFill->get_gameObject()->SetActive(status.isRunning);
    const float width = progressBox.width * static_cast<float>(std::clamp(status.fraction, 0.0, 1.0));
    const float left = progressBox.x - progressBox.width / 2;
    place(panel.progressFill->get_rectTransform(), {left + width / 2, progressBox.y, width, progressBox.height});
}

// Takes the place of a song's card.
void showMessage(const std::string& title, const std::string& text) {
    panel.titleText->set_text(title);
    panel.artistText->set_text(text);
    panel.statusText->set_text("");
    panel.playButton->get_gameObject()->SetActive(false);
    panel.importButton->get_gameObject()->SetActive(false);
    panel.cover->set_sprite(loadSprite(paths::defaultCover));
    showProgress(JobStatus{});
}

void showDownloadStatus(const OnlineSong& song) {
    OnlineLibrary& library = OnlineLibrary::instance();
    const Download* download = library.findDownload(song);
    JobStatus shownProgress;
    if (download && download->state == DownloadState::Downloading) {
        shownProgress = library.downloadStatus();
    }
    panel.statusText->set_text(downloadText(song));
    showProgress(shownProgress);
}

void showImportStatus(const ImportEntry& entry) {
    std::string text = stateText(entry);
    if (!notice.empty()) {
        text = notice;
    }
    panel.statusText->set_text(text);

    JobStatus shownProgress;
    if (entry.state == ImportState::Importing) {
        shownProgress = JobRunner::instance().status();
    }
    showProgress(shownProgress);
}

// The parts of the card that change while a job runs.
void showStatus() {
    if (!panel.statusText || !onlineMessage().empty()) {
        return;
    }
    if (const ImportEntry* entry = selectedEntry()) {
        showImportStatus(*entry);
        return;
    }
    if (const OnlineSong* song = selectedOnlineSong()) {
        showDownloadStatus(*song);
    }
}

void showImportCard(const ImportEntry& entry) {
    const SongTitle title = songTitle(entry.song);
    panel.titleText->set_text(title.title);
    panel.artistText->set_text(title.artist);
    panel.cover->set_sprite(songCover(entry));

    const bool isReady = entry.state == ImportState::Ready;
    panel.playButton->get_gameObject()->SetActive(isReady);
    panel.importButton->get_gameObject()->SetActive(!isReady);
    BSML::Lite::SetButtonText(panel.importButton, importAction(entry.state));
}

void showOnlineCard(const OnlineSong& song) {
    panel.titleText->set_text(song.title);
    panel.artistText->set_text(artistText(song));
    panel.cover->set_sprite(onlineCover(song));
    panel.playButton->get_gameObject()->SetActive(false);
    panel.importButton->get_gameObject()->SetActive(true);
    BSML::Lite::SetButtonText(panel.importButton, downloadAction(song));
}

void showCard() {
    if (const std::string message = onlineMessage(); !message.empty()) {
        showMessage("YouTube Music", message);
        return;
    }
    const ImportEntry* entry = selectedEntry();
    const OnlineSong* onlineSong = selectedOnlineSong();
    if (!entry && !onlineSong) {
        showMessage("No songs yet", "Search YouTube or copy audio files to the Music folder");
        return;
    }
    if (entry) {
        showImportCard(*entry);
    } else {
        showOnlineCard(*onlineSong);
    }
    showStatus();
}

bool isSelectionKept() {
    if (songFilter == SongFilter::Online) {
        return std::ranges::find(listedSongs, selectedSong) != listedSongs.end();
    }
    return selectedEntry() != nullptr;
}

// Selects the first song in the list if the selected one cannot stay.
void chooseSelectedSong() {
    if (isSelectionKept() || listedSongs.empty()) {
        return;
    }
    selectedSong = listedSongs.front();
    notice.clear();
}

using Rows = ListW<BSML::CustomCellInfo*>;

void addEntryRow(Rows& rows, const ImportEntry& entry) {
    listedSongs.push_back(entry.song);
    rows->Add(BSML::CustomCellInfo::construct(songTitle(entry.song).title, rowDetail(entry), songCover(entry)));
}

// A result that is on the headset already shows its import.
void addOnlineRow(Rows& rows, const OnlineSong& song) {
    const std::filesystem::path path = OnlineLibrary::instance().songPath(song);
    const bool isListedAlready = std::ranges::find(listedSongs, path) != listedSongs.end();
    if (isListedAlready) {
        return;
    }
    if (const ImportEntry* entry = findEntry(path)) {
        addEntryRow(rows, *entry);
        return;
    }
    listedSongs.push_back(path);
    rows->Add(BSML::CustomCellInfo::construct(song.title, onlineRowDetail(song), onlineCover(song)));
}

void addOnlineRows(Rows& rows) {
    for (const OnlineSong& song : OnlineLibrary::instance().results()) {
        addOnlineRow(rows, song);
    }
}

void addHeadsetRows(Rows& rows) {
    for (const ImportEntry& entry : Importer::instance().entries()) {
        if (isListed(entry)) {
            addEntryRow(rows, entry);
        }
    }
}

// Fills the list's rows. The selected song may be missing from them, except among search results.
void updateRows() {
    listedSongs.clear();
    auto rows = Rows::New();
    if (songFilter == SongFilter::Online) {
        addOnlineRows(rows);
    } else {
        addHeadsetRows(rows);
    }
    panel.songList->data = rows;
    chooseSelectedSong();
}

void markSelectedRow() {
    const auto row = std::find(listedSongs.begin(), listedSongs.end(), selectedSong);
    if (row == listedSongs.end()) {
        panel.songList->tableView->ClearSelection();
        return;
    }
    panel.songList->tableView->SelectCellWithIdx(static_cast<int>(row - listedSongs.begin()), false);
}

void showSongs() {
    updateRows();
    panel.songList->tableView->ReloadDataKeepingPosition();
    markSelectedRow();
}

// Shows the search's or filter's songs from the top.
void showFilteredSongs() {
    if (songFilter == SongFilter::Online) {
        OnlineLibrary::instance().search(searchText);
    }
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

void playPreview() {
    if (selectedEntry()) {
        SongPreview::instance().play(selectedSong);
        return;
    }
    if (const OnlineSong* song = selectedOnlineSong()) {
        SongPreview::instance().play(*song);
    }
}

void selectSong(int row) {
    if (row < 0 || row >= static_cast<int>(listedSongs.size())) {
        return;
    }
    selectedSong = listedSongs[row];
    notice.clear();
    playPreview();
    showCard();
}

void showNotice(const std::string& text) {
    notice = text;
    showStatus();
}

void playSelectedSong() {
    const Importer& importer = Importer::instance();
    playLevel(importer.levelFolder(selectedSong), importer.difficulty(), showNotice);
}

void downloadOrCancel(const OnlineSong& song) {
    OnlineLibrary& library = OnlineLibrary::instance();
    const Download* download = library.findDownload(song);
    if (download && download->state != DownloadState::Failed) {
        library.cancelDownload(song);
        return;
    }
    // Asking YouTube for the same song twice at once makes refusals likelier.
    SongPreview::instance().stopLoading();
    library.download(song);
}

// The card's button for songs that cannot be played yet.
void obtainSelectedSong() {
    const ImportEntry* entry = selectedEntry();
    const OnlineSong* onlineSong = selectedOnlineSong();
    if (!entry && onlineSong) {
        downloadOrCancel(*onlineSong);
        return;
    }
    if (!entry) {
        return;
    }
    if (entry->state == ImportState::Importing) {
        Importer::instance().skipCurrent();
        return;
    }
    notice.clear();
    Importer::instance().importNow(selectedSong);
}

HMUI::CurvedTextMeshPro* addText(UnityEngine::Transform* root, float fontSize, const Box& box, UnityEngine::Color color) {
    auto* label = BSML::Lite::CreateText(root, "", TMPro::FontStyles::Normal, fontSize);
    place(label->get_rectTransform(), box);
    label->set_color(color);
    label->set_alignment(TMPro::TextAlignmentOptions::Center);
    label->set_overflowMode(TMPro::TextOverflowModes::Ellipsis);
    return label;
}

HMUI::ImageView* addImage(UnityEngine::Transform* root, UnityEngine::Sprite* sprite, const Box& box, UnityEngine::Color color) {
    auto* image = BSML::Lite::CreateImage(root, sprite);
    place(image->get_rectTransform(), box);
    image->set_color(color);
    return image;
}

struct SegmentsTag : BSML::TextSegmentedControlTag {
    using BSML::TextSegmentedControlTag::CreateObject;
};

void addSegments(UnityEngine::Transform* root, const std::vector<std::string_view>& names, int selected, const Box& box,
                 const std::function<void(int)>& onSelected) {
    auto object = SegmentsTag{}.CreateObject(root);
    auto control = object->GetComponent<HMUI::TextSegmentedControl*>();
    place(object->get_transform().cast<UnityEngine::RectTransform>(), box);

    auto texts = ListW<StringW>::New();
    for (std::string_view name : names) {
        texts->Add(name);
    }
    control->SetTexts(*reinterpret_cast<System::Collections::Generic::List_1<StringW>*>(texts.convert()), nullptr);
    control->SelectCellWithNumber(selected);
    control->add_didSelectCellEvent(custom_types::MakeDelegate<System::Action_2<UnityW<HMUI::SegmentedControl>, int>*>(
        std::function<void(UnityW<HMUI::SegmentedControl>, int)>(
            [onSelected](UnityW<HMUI::SegmentedControl>, int index) { onSelected(index); })));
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
    addSegments(root, {"All", "Playable", "Not played", "YouTube"}, static_cast<int>(songFilter), filterBox, [](int index) {
        songFilter = static_cast<SongFilter>(index);
        showFilteredSongs();
    });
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

struct ExtraSwitch {
    const char* name;
    bool ExtraSwitches::* isOn;
};

constexpr std::array<ExtraSwitch, 5> extraSwitches{{
    {"Arcs", &ExtraSwitches::arcs},
    {"Chains", &ExtraSwitches::chains},
    {"Bombs", &ExtraSwitches::bombs},
    {"Walls", &ExtraSwitches::walls},
    {"Lights", &ExtraSwitches::lights},
}};

// Struck through when off, so that it does not depend on colour alone.
void showSwitch(BSML::ClickableText* label, bool isOn) {
    UnityEngine::Color color = offColor;
    TMPro::FontStyles style = TMPro::FontStyles::Strikethrough;
    if (isOn) {
        color = activeColor;
        style = TMPro::FontStyles::Normal;
    }
    label->set_defaultColor(color);
    label->set_fontStyle(style);
    label->UpdateHighlight();
}

void toggleSwitch(std::size_t index) {
    notice.clear();
    LevelSettings settings = Importer::instance().chosenSettings();
    bool& isOn = settings.extras.*extraSwitches[index].isOn;
    isOn = !isOn;
    showSwitch(panel.switchTexts[index], isOn);
    Importer::instance().setSettings(settings);
}

void addSwitches(UnityEngine::Transform* root) {
    const float width = switchesBox.width / extraSwitches.size();
    const float left = switchesBox.x - switchesBox.width / 2;
    for (std::size_t index = 0; index < extraSwitches.size(); index++) {
        auto* label = BSML::Lite::CreateClickableText(root, extraSwitches[index].name, TMPro::FontStyles::Normal, 3.6f,
                                                      [index] { toggleSwitch(index); });
        place(label->get_rectTransform(), {left + width * (index + 0.5f), switchesBox.y, width, switchesBox.height});
        label->set_alignment(TMPro::TextAlignmentOptions::Center);
        label->set_overflowMode(TMPro::TextOverflowModes::Overflow);
        panel.switchTexts[index] = label;
        showSwitch(label, Importer::instance().chosenSettings().extras.*extraSwitches[index].isOn);
    }
}

void showStage() {
    const std::optional<Stage> stage = Importer::instance().chosenSettings().stage;
    if (!stage) {
        panel.stageText->set_text("Auto stage");
        return;
    }
    panel.stageText->set_text(std::string(stageName(*stage)));
}

// The automatic choice comes before the first stage.
void changeStage(int step) {
    notice.clear();
    LevelSettings settings = Importer::instance().chosenSettings();
    constexpr int choiceCount = static_cast<int>(allStages.size()) + 1;
    int choice = 0;
    if (settings.stage) {
        choice = 1 + static_cast<int>(*settings.stage);
    }
    choice = (choice + step + choiceCount) % choiceCount;
    settings.stage.reset();
    if (choice > 0) {
        settings.stage = allStages.at(choice - 1);
    }
    Importer::instance().setSettings(settings);
    showStage();
}

void addStageStep(UnityEngine::Transform* root, const std::string& arrow, int step, const Box& box) {
    auto* label = BSML::Lite::CreateClickableText(root, arrow, TMPro::FontStyles::Normal, 4.5f, [step] { changeStage(step); });
    place(label->get_rectTransform(), box);
    label->set_alignment(TMPro::TextAlignmentOptions::Center);
    label->set_overflowMode(TMPro::TextOverflowModes::Overflow);
}

void addStage(UnityEngine::Transform* root) {
    addStageStep(root, "<", -1, previousStageBox);
    panel.stageText = addText(root, 3.2f, stageBox, activeColor);
    addStageStep(root, ">", 1, nextStageBox);
    showStage();
}

void addSongList(UnityEngine::Transform* root) {
    panel.songList = BSML::Lite::CreateScrollableList(root, {listBox.width, listBox.height}, selectSong);
    // The list sits in a column with its page buttons.
    place(panel.songList->get_transform()->get_parent().cast<UnityEngine::RectTransform>(), listBox);
}

void addCard(UnityEngine::Transform* root) {
    auto card = UnityEngine::GameObject::New_ctor("AutoChartCard");
    card->get_transform()->SetParent(root, false);
    place(card->AddComponent<UnityEngine::RectTransform*>(), cardBox);
    card->AddComponent<BSML::Backgroundable*>()->ApplyBackground("round-rect-panel");
}

void addActions(UnityEngine::Transform* root) {
    const UnityEngine::Vector2 position{actionBox.x, actionBox.y};
    const UnityEngine::Vector2 size{actionBox.width, actionBox.height};
    panel.playButton = BSML::Lite::CreateUIButton(root, "Play", "PlayButton", position, size, playSelectedSong);
    panel.importButton = BSML::Lite::CreateUIButton(root, "Import now", position, size, obtainSelectedSong);
    place(panel.playButton->get_transform().cast<UnityEngine::RectTransform>(), actionBox);
    place(panel.importButton->get_transform().cast<UnityEngine::RectTransform>(), actionBox);
}

void buildPanel(HMUI::ViewController* viewController) {
    panel.viewController = viewController;
    UnityEngine::Transform* root = viewController->get_transform();
    UnityEngine::Sprite* whitePixel = BSML::Utilities::ImageResources::GetWhitePixel();

    addSearch(root);
    addFilter(root);
    addSongList(root);
    addCard(root);
    panel.cover = addImage(root, loadSprite(paths::defaultCover), coverBox, {1, 1, 1, 1});
    panel.titleText = addText(root, 5.5f, titleBox, {1, 1, 1, 1});
    panel.artistText = addText(root, 3.6f, artistBox, mutedColor);
    addDifficulty(root);
    addSwitches(root);
    addStage(root);
    addActions(root);
    panel.statusText = addText(root, 3.0f, statusBox, mutedColor);
    panel.progressTrack = addImage(root, whitePixel, progressBox, trackColor);
    panel.progressFill = addImage(root, whitePixel, progressBox, fillColor);
}

void didActivate(HMUI::ViewController* viewController, bool firstActivation, bool addedToHierarchy, bool) {
    logger.info("Menu opened, first activation: {}", firstActivation);
    if (firstActivation) {
        buildPanel(viewController);
        JobRunner::instance().onStatusChanged = showStatus;
        Importer::instance().onChanged = showImports;
        OnlineLibrary::instance().onChanged = showImports;
        OnlineLibrary::instance().onDownloadProgress(showStatus);
        SongPreview::instance().onChanged = showStatus;
    }
    // After a level the panel comes back without being added again, and the notice holds the result.
    if (addedToHierarchy) {
        notice.clear();
    }
    Importer::instance().rescan();
    showSongs();
    showCard();
    resumeBackgroundWork();
}

}

void registerMenu() {
    BSML::Register::RegisterMainMenuViewControllerMethod("AutoChart", "AutoChart", "Songs become levels on their own", didActivate);
}

bool isMenuOpen() {
    return panel.viewController && panel.viewController->get_isActiveAndEnabled();
}

}
