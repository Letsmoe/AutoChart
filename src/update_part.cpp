#include "update_part.hpp"

#include "menu_widgets.hpp"
#include "mod_updates.hpp"

#include "bsml/shared/BSML-Lite.hpp"

#include "TMPro/TextAlignmentOptions.hpp"
#include "UnityEngine/Application.hpp"

#include <algorithm>
#include <cmath>
#include <string>

namespace autochart {
namespace {

constexpr Box updateCardBox{0, 32, 70, 15};
constexpr Box updateTitleBox{-10, 35, 44, 6};
constexpr Box updateDetailBox{-10, 29, 44, 6};
constexpr Box updateButtonBox{23, 32, 20, 8};

constexpr float updateTitleFontSize = 4.2f;
constexpr float updateDetailFontSize = 3.2f;

struct Part {
    UnityW<UnityEngine::GameObject> card;
    UnityW<HMUI::CurvedTextMeshPro> title;
    UnityW<HMUI::CurvedTextMeshPro> detail;
    UnityW<UnityEngine::UI::Button> button;
};

Part part;

std::string titleText(UpdateState state, const std::string& version) {
    switch (state) {
        case UpdateState::Nothing:
            return "";
        case UpdateState::Installing:
            return "Updating to " + version;
        case UpdateState::Ready:
            return version + " is installed";
        case UpdateState::Available:
        case UpdateState::NeedsOtherMods:
        case UpdateState::Failed:
            break;
    }
    return "AutoChart " + version + " is out";
}

std::string detailText(ModUpdates& updates) {
    switch (updates.state()) {
        case UpdateState::Nothing:
            return "";
        case UpdateState::Installing:
            return std::to_string(std::lround(100 * std::clamp(updates.fraction(), 0.0, 1.0))) + " %";
        case UpdateState::Ready:
            return "Start the game again to play it";
        case UpdateState::NeedsOtherMods:
            return "Get it with ModsBeforeFriday";
        case UpdateState::Failed:
            return updates.failure();
        case UpdateState::Available:
            break;
    }
    return updates.update().notes;
}

std::string buttonText(UpdateState state) {
    if (state == UpdateState::Ready) {
        return "Quit game";
    }
    if (state == UpdateState::Failed) {
        return "Try again";
    }
    return "Update";
}

void press() {
    if (ModUpdates::instance().state() == UpdateState::Ready) {
        UnityEngine::Application::Quit();
        return;
    }
    ModUpdates::instance().install();
}

HMUI::CurvedTextMeshPro* addLine(UnityEngine::Transform* root, float fontSize, const Box& box, UnityEngine::Color color) {
    auto* text = addText(root, fontSize, box, color);
    text->set_alignment(TMPro::TextAlignmentOptions::Left);
    return text;
}

}

void buildUpdatePart(UnityEngine::Transform* root) {
    part.card = addPart(root, "AutoChartUpdate");
    UnityEngine::Transform* card = part.card->get_transform();
    addBackground(card, updateCardBox);
    part.title = addLine(card, updateTitleFontSize, updateTitleBox, cyanColor);
    part.detail = addLine(card, updateDetailFontSize, updateDetailBox, mutedColor);
    part.button = addSmallButton(card, "Update", updateButtonBox, press);
    ModUpdates::instance().onChanged = showUpdatePart;
    showUpdatePart();
}

void showUpdatePart() {
    if (!part.card) {
        return;
    }
    ModUpdates& updates = ModUpdates::instance();
    const UpdateState state = updates.state();
    part.card->SetActive(state != UpdateState::Nothing);
    if (state == UpdateState::Nothing) {
        return;
    }
    part.title->set_text(titleText(state, updates.update().version));
    part.detail->set_text(detailText(updates));
    part.button->get_gameObject()->SetActive(state != UpdateState::Installing && state != UpdateState::NeedsOtherMods);
    BSML::Lite::SetButtonText(part.button, buttonText(state));
}

void animateUpdatePart() {
    ModUpdates& updates = ModUpdates::instance();
    if (part.card && updates.state() == UpdateState::Installing) {
        part.detail->set_text(detailText(updates));
    }
}

}
