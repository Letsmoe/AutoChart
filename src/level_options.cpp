#include "level_options.hpp"

#include "importer.hpp"
#include "menu_widgets.hpp"

#include "bsml/shared/BSML-Lite.hpp"

#include "TMPro/TextAlignmentOptions.hpp"

#include <array>
#include <string>

namespace autochart {
namespace {

constexpr Box headingBox{0, -6, 80, 7};
constexpr Box firstSwitchBox{-22, -13, 40, 7};
constexpr float columnDistance = 44;
constexpr float rowDistance = 7;
constexpr Box stageLabelBox{-33, -36, 16, 8};
constexpr Box previousStageBox{-18, -36, 10, 8};
constexpr Box stageBox{5, -36, 34, 8};
constexpr Box nextStageBox{30, -36, 10, 8};

constexpr float headingFontSize = 5;
constexpr float stageFontSize = 4;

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

UnityW<HMUI::CurvedTextMeshPro> stageText;
std::function<void()> changeListener;

void setSwitch(std::size_t index, bool isOn) {
    changeListener();
    LevelSettings settings = Importer::instance().chosenSettings();
    settings.extras.*extraSwitches[index].isOn = isOn;
    Importer::instance().setSettings(settings);
}

// Two beside each other.
void addSwitch(UnityEngine::Transform* root, std::size_t index) {
    const std::size_t column = index % 2;
    const std::size_t row = index / 2;
    Box box = firstSwitchBox;
    box.x += static_cast<float>(column) * columnDistance;
    box.y -= static_cast<float>(row) * rowDistance;
    const bool isOn = Importer::instance().chosenSettings().extras.*extraSwitches[index].isOn;
    auto* toggle = BSML::Lite::CreateToggle(root, extraSwitches[index].name, isOn, [index](bool isOn) { setSwitch(index, isOn); });
    place(toggle->get_transform().cast<UnityEngine::RectTransform>(), box);
}

void showStage() {
    const std::optional<Stage> stage = Importer::instance().chosenSettings().stage;
    if (!stage) {
        stageText->set_text("Fits the song");
        return;
    }
    stageText->set_text(std::string(stageName(*stage)));
}

// The automatic choice comes before the first stage.
void changeStage(int step) {
    changeListener();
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

void addStage(UnityEngine::Transform* root) {
    auto* label = addText(root, stageFontSize, stageLabelBox, activeColor);
    label->set_text("Stage");
    label->set_alignment(TMPro::TextAlignmentOptions::Left);
    addSmallButton(root, "<", previousStageBox, [] { changeStage(-1); });
    stageText = addText(root, stageFontSize, stageBox, activeColor);
    addSmallButton(root, ">", nextStageBox, [] { changeStage(1); });
    showStage();
}

}

void buildLevelOptions(UnityEngine::Transform* root, const std::function<void()>& onChange) {
    changeListener = onChange;
    addText(root, headingFontSize, headingBox, activeColor)->set_text("Levels you generate");
    for (std::size_t index = 0; index < extraSwitches.size(); index++) {
        addSwitch(root, index);
    }
    addStage(root);
}

}
