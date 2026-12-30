#include "workout_page.hpp"

#include "autochart/level_charts.hpp"
#include "community_library.hpp"
#include "level_queue.hpp"
#include "menu_widgets.hpp"
#include "paths.hpp"
#include "workout_library.hpp"

#include "bsml/shared/BSML-Lite.hpp"

#include "TMPro/TextOverflowModes.hpp"

#include <algorithm>
#include <string>
#include <vector>

namespace autochart {
namespace {

constexpr Box headingBox{37, 27.5f, 62, 11};

constexpr Box shorterBox{20, 19.5f, 10, 7};
constexpr Box minutesBox{37, 19.5f, 22, 8};
constexpr Box longerBox{54, 19.5f, 10, 7};
constexpr Box levelLabelBox{37, 12.5f, 62, 6};
constexpr Box levelBox{37, 7, 64, 6.5f};
constexpr Box toughnessLabelBox{37, 0.5f, 62, 6};
constexpr Box toughnessBox{37, -5, 62, 6.5f};
constexpr Box planBox{37, -14, 62, 9};
constexpr Box shuffleBox{23, -35, 28, 7};
constexpr Box closeBox{52, -35, 24, 7};

constexpr Box progressTextBox{37, 20, 62, 6};
constexpr Box bigBox{37, 11, 62, 14};
constexpr Box levelTitleBox{37, 0.5f, 62, 11};
constexpr Box levelDetailBox{37, -7, 62, 10};
constexpr Box noticeBox{37, -16, 62, 9};
constexpr Box firstControlBox{16, -26, 20, 8};
constexpr Box secondControlBox{37, -26, 20, 8};
constexpr Box stopBox{58, -26, 20, 8};

constexpr float countdownFontSize = 11;
constexpr float wordFontSize = 6;
constexpr float segmentFontSize = 3;
constexpr int minuteStep = 5;

struct SetupPart {
    UnityW<UnityEngine::GameObject> part;
    UnityW<HMUI::CurvedTextMeshPro> minutesText;
    UnityW<HMUI::TextSegmentedControl> levelSegments;
    UnityW<HMUI::TextSegmentedControl> toughnessSegments;
    UnityW<HMUI::CurvedTextMeshPro> planText;
    UnityW<UnityEngine::UI::Button> startButton;
};

struct RunPart {
    UnityW<UnityEngine::GameObject> part;
    UnityW<HMUI::CurvedTextMeshPro> headingText;
    UnityW<HMUI::CurvedTextMeshPro> progressText;
    UnityW<HMUI::CurvedTextMeshPro> bigText;
    UnityW<HMUI::CurvedTextMeshPro> titleText;
    UnityW<HMUI::CurvedTextMeshPro> detailText;
    UnityW<HMUI::CurvedTextMeshPro> noticeText;
    UnityW<UnityEngine::UI::Button> firstButton;
    UnityW<UnityEngine::UI::Button> skipButton;
    UnityW<UnityEngine::UI::Button> stopButton;
    UnityW<UnityEngine::UI::Button> doneButton;
};

SetupPart setup;
RunPart running;
bool isSetupOpen = false;
std::function<void()> changeListener;

LevelQueue& queue() {
    return LevelQueue::instance();
}

WorkoutLibrary& workout() {
    return WorkoutLibrary::instance();
}

void change() {
    changeListener();
}

// Texts of players and level makers are no markup.
HMUI::CurvedTextMeshPro* addPlainText(UnityEngine::Transform* root, float fontSize, const Box& box, UnityEngine::Color color) {
    auto* text = addText(root, fontSize, box, color);
    text->set_richText(false);
    return text;
}

UnityEngine::UI::Button* addButton(UnityEngine::Transform* root, const std::string& text, const Box& box,
                                   const std::function<void()>& onClick) {
    auto* button = BSML::Lite::CreateUIButton(root, text, {box.x, box.y}, {box.width, box.height}, onClick);
    place(button, box);
    return button;
}

// Short texts that are large for their box, which an ellipsis would swallow.
HMUI::CurvedTextMeshPro* addLargeText(UnityEngine::Transform* root, float fontSize, const Box& box, UnityEngine::Color color) {
    auto* text = addText(root, fontSize, box, color);
    text->set_overflowMode(TMPro::TextOverflowModes::Overflow);
    return text;
}

// The size is only read when the names are set.
HMUI::TextSegmentedControl* addSmallSegments(UnityEngine::Transform* root, const std::vector<std::string_view>& names, int selected,
                                             const Box& box, const std::function<void(int)>& onSelected) {
    auto* segments = addSegments(root, names, selected, box, onSelected);
    segments->_fontSize = segmentFontSize;
    setSegments(segments, names, selected);
    return segments;
}

void startWorkout() {
    std::vector<RunEntry> entries = workout().entries();
    if (entries.empty()) {
        return;
    }
    isSetupOpen = false;
    queue().start("Workout", std::move(entries));
}

void addMinutesRow(UnityEngine::Transform* root) {
    addButton(root, "<", shorterBox, [] { workout().addMinutes(-minuteStep); });
    setup.minutesText = addLargeText(root, wordFontSize, minutesBox, activeColor);
    addButton(root, ">", longerBox, [] { workout().addMinutes(minuteStep); });
}

void addSetupPart(UnityEngine::Transform* root) {
    setup.part = addPart(root, "AutoChartWorkoutSetup");
    UnityEngine::Transform* part = setup.part->get_transform();
    addText(part, titleFontSize, headingBox, activeColor)->set_text("Workout");
    addMinutesRow(part);
    addText(part, artistFontSize, levelLabelBox, mutedColor)->set_text("Your level");
    setup.levelSegments = addSmallSegments(part, workout().levelNames(), 0, levelBox, [](int index) { workout().setLevelChoice(index); });
    addText(part, artistFontSize, toughnessLabelBox, mutedColor)->set_text("How hard");
    setup.toughnessSegments = addSmallSegments(part, {"Relaxed", "Steady", "Tough"}, static_cast<int>(workout().toughness()), toughnessBox,
                                               [](int index) { workout().setToughness(static_cast<Toughness>(index)); });
    setup.planText = addText(part, statusFontSize, planBox, mutedColor);
    setup.planText->set_enableWordWrapping(true);
    setup.startButton = addMainButton(part, "Start", startWorkout);
    addButton(part, "Other mix", shuffleBox, [] { workout().shuffle(); });
    addButton(part, "Close", closeBox, toggleWorkoutSetup);
}

// Pauses or goes on, whichever fits the state.
void pressFirstButton() {
    switch (queue().run().state()) {
        case RunState::Paused:
            queue().resume();
            return;
        case RunState::Playing:
            queue().goOn();
            return;
        case RunState::Countdown:
        case RunState::Preparing:
            queue().pause();
            return;
        case RunState::Idle:
        case RunState::Finished:
            return;
    }
}

void addRunPart(UnityEngine::Transform* root) {
    running.part = addPart(root, "AutoChartWorkoutRun");
    UnityEngine::Transform* part = running.part->get_transform();
    running.headingText = addPlainText(part, titleFontSize, headingBox, activeColor);
    running.progressText = addText(part, artistFontSize, progressTextBox, mutedColor);
    running.bigText = addLargeText(part, countdownFontSize, bigBox, cyanColor);
    running.titleText = addPlainText(part, titleFontSize, levelTitleBox, activeColor);
    running.detailText = addPlainText(part, artistFontSize, levelDetailBox, mutedColor);
    running.detailText->set_enableWordWrapping(true);
    running.noticeText = addPlainText(part, statusFontSize, noticeBox, mutedColor);
    running.noticeText->set_enableWordWrapping(true);
    running.firstButton = addButton(part, "Pause", firstControlBox, pressFirstButton);
    running.skipButton = addButton(part, "Skip", secondControlBox, [] { queue().skip(); });
    running.stopButton = addButton(part, "Stop", stopBox, [] { queue().stop(); });
    running.doneButton = addMainButton(part, "Done", [] { queue().close(); });
}

std::string entryDetail(const RunEntry& entry) {
    const std::string difficulty(difficultyLabel(entry.difficulty));
    if (entry.note.empty()) {
        return difficulty;
    }
    return entry.note + " - " + difficulty;
}

std::string firstButtonText(RunState state) {
    if (state == RunState::Paused) {
        return "Resume";
    }
    if (state == RunState::Playing) {
        return "Go on";
    }
    return "Pause";
}

void showBigText(const std::string& text, float fontSize) {
    running.bigText->set_text(text);
    running.bigText->set_fontSize(fontSize);
}

// Changes while the state does not.
void showBig() {
    const LevelRun& run = queue().run();
    switch (run.state()) {
        case RunState::Countdown:
            showBigText(std::to_string(run.secondsLeft()), countdownFontSize);
            return;
        case RunState::Paused:
            showBigText("Paused", wordFontSize);
            return;
        case RunState::Preparing:
            showBigText(queue().waitingText(), wordFontSize);
            return;
        case RunState::Playing:
            showBigText("Playing", wordFontSize);
            return;
        case RunState::Idle:
        case RunState::Finished:
            showBigText("", wordFontSize);
            return;
    }
}

// Without a best moment there is room to say why the last level was skipped.
std::string summaryNotice(const LevelRun& run) {
    const std::string bestMoment = bestMomentText(run.summary());
    if (bestMoment.empty()) {
        return run.notice();
    }
    return bestMoment;
}

void showSummary() {
    const LevelRun& run = queue().run();
    running.headingText->set_text(queue().title() + " done");
    running.progressText->set_text("");
    running.titleText->set_text("");
    running.detailText->set_text(summaryText(run.summary()));
    running.noticeText->set_text(summaryNotice(run));
}

void showNextLevel() {
    const LevelRun& run = queue().run();
    running.headingText->set_text(queue().title());
    running.progressText->set_text("Level " + std::to_string(run.position() + 1) + " of " + std::to_string(run.entries().size()));
    running.titleText->set_text(run.entry()->title);
    running.detailText->set_text(entryDetail(*run.entry()));
    running.noticeText->set_text(run.notice());
}

void showRun() {
    const RunState state = queue().run().state();
    const bool isFinished = state == RunState::Finished;
    running.firstButton->get_gameObject()->SetActive(!isFinished);
    running.stopButton->get_gameObject()->SetActive(!isFinished);
    running.skipButton->get_gameObject()->SetActive(!isFinished && state != RunState::Playing);
    running.doneButton->get_gameObject()->SetActive(isFinished);
    BSML::Lite::SetButtonText(running.firstButton, firstButtonText(state));
    showBig();
    if (isFinished) {
        showSummary();
        return;
    }
    showNextLevel();
}

void showSetup() {
    setup.minutesText->set_text(std::to_string(workout().minutes()) + " min");
    setSegments(setup.levelSegments, workout().levelNames(), workout().levelChoice());
    setup.planText->set_text(workout().statusText());
    const bool canStart = !workout().isLooking() && !workout().plan().levels.empty();
    setup.startButton->get_gameObject()->SetActive(canStart);
}

std::filesystem::path entryPicture(const RunEntry& entry) {
    if (entry.download) {
        return CommunityLibrary::instance().cover(*entry.download);
    }
    const std::filesystem::path cover = levelCoverFile(entry.folder);
    if (cover.empty()) {
        return paths::defaultCover;
    }
    return cover;
}

std::vector<RunEntry> listedEntries() {
    if (queue().run().isActive()) {
        return queue().run().entries();
    }
    return workout().entries();
}

// Empty before the run starts.
std::string standingText(std::size_t index) {
    const LevelRun& run = queue().run();
    if (!run.isActive()) {
        return "";
    }
    if (index < run.position()) {
        return "Done - ";
    }
    if (index == run.position()) {
        return "Next - ";
    }
    return "";
}

}

void buildWorkoutCard(UnityEngine::Transform* root, const std::function<void()>& onChanged) {
    changeListener = onChanged;
    addSetupPart(root);
    addRunPart(root);
    hideWorkoutCard();
    queue().onChanged = change;
    workout().onChanged = change;
}

void toggleWorkoutSetup() {
    if (queue().run().isActive()) {
        return;
    }
    if (isSetupOpen) {
        closeWorkoutSetup();
    } else {
        isSetupOpen = true;
        workout().look();
    }
    change();
}

void closeWorkoutSetup() {
    isSetupOpen = false;
    workout().cancel();
}

bool isWorkoutShown() {
    return isSetupOpen || queue().run().isActive();
}

void showWorkoutCard() {
    const bool isRunning = queue().run().isActive();
    setup.part->SetActive(!isRunning);
    running.part->SetActive(isRunning);
    if (isRunning) {
        showRun();
        return;
    }
    showSetup();
}

void hideWorkoutCard() {
    setup.part->SetActive(false);
    running.part->SetActive(false);
}

void animateWorkoutCard() {
    queue().tick();
    if (queue().run().isActive()) {
        showBig();
        return;
    }
    // Looking is given up when a level is played.
    if (isSetupOpen && !workout().wasLooked() && !workout().isLooking()) {
        workout().look();
    }
}

ListW<BSML::CustomCellInfo*> workoutRows() {
    auto rows = ListW<BSML::CustomCellInfo*>::New();
    const std::vector<RunEntry> entries = listedEntries();
    std::vector<CommunityLevel> downloads;
    for (std::size_t index = 0; index < entries.size(); index++) {
        const RunEntry& entry = entries[index];
        if (entry.download) {
            downloads.push_back(*entry.download);
        }
        const std::string title = std::to_string(index + 1) + ". " + entry.title;
        const std::string detail = standingText(index) + entryDetail(entry);
        rows->Add(BSML::CustomCellInfo::construct(title, detail, loadSprite(entryPicture(entry))));
    }
    CommunityLibrary::instance().showCovers(std::move(downloads));
    return rows;
}

std::optional<int> selectedWorkoutRow() {
    const LevelRun& run = queue().run();
    if (!run.isActive() || !run.entry()) {
        return std::nullopt;
    }
    return static_cast<int>(run.position());
}

}
