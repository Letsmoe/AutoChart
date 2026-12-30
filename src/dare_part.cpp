#include "dare_part.hpp"

#include "autochart/community_levels.hpp"
#include "menu_widgets.hpp"
#include "score_dares.hpp"

#include "UnityEngine/GameObject.hpp"

namespace autochart {
namespace {

constexpr Box headingBox{37, 27, 62, 9};
constexpr Box firstLineBox{37, 18, 64, 7};
constexpr Box secondLineBox{37, 13, 64, 7};
constexpr Box thirdLineBox{37, 8, 64, 7};
constexpr Box addressBox{37, -5, 66, 9};
constexpr Box makeBox{37, -16, 28, 8};
constexpr Box backBox{37, -32, 26, 7};
constexpr float lineFontSize = 3.4f;
constexpr float addressFontSize = 4;

struct DarePart {
    UnityW<UnityEngine::GameObject> part;
    UnityW<UnityEngine::GameObject> makePart;
    UnityW<HMUI::CurvedTextMeshPro> addressText;
    std::function<void()> onBack;
    std::string playId;
};

DarePart dare;

void addLine(UnityEngine::Transform* root, const std::string& text, const Box& box) {
    addText(root, lineFontSize, box, mutedColor)->set_text(text);
}

std::string addressLine() {
    const ScoreDares& dares = ScoreDares::instance();
    if (dares.isMakingLink()) {
        return "Making the link";
    }
    if (!dares.linkFailure().empty()) {
        return dares.linkFailure();
    }
    return dares.linkAddress();
}

void showLink() {
    dare.makePart->SetActive(ScoreDares::instance().linkAddress().empty() && !ScoreDares::instance().isMakingLink());
    dare.addressText->set_text(addressLine());
}

void makeLink() {
    ScoreDares::instance().makeLink(dare.playId);
    showLink();
}

}

void addDarePart(UnityEngine::Transform* root, const std::function<void()>& onBack) {
    dare.onBack = onBack;
    dare.part = addPart(root, "AutoChartDare");
    UnityEngine::Transform* part = dare.part->get_transform();
    addText(part, artistFontSize, headingBox, activeColor)->set_text("Dare a friend");
    addLine(part, "Everybody with the link can see your best score", firstLineBox);
    addLine(part, "here and race your head and hand movements.", secondLineBox);
    addLine(part, "You can switch it off on " + siteName() + ".", thirdLineBox);
    dare.addressText = addText(part, addressFontSize, addressBox, cyanColor);
    dare.addressText->set_richText(false);
    dare.makePart = addPart(part, "AutoChartDareMake");
    addSmallButton(dare.makePart->get_transform(), "Make link", makeBox, makeLink);
    addSmallButton(part, "Back", backBox, [] { dare.onBack(); });
    ScoreDares::instance().onLinkChanged = showLink;
}

void openDarePart(const std::string& playId) {
    dare.playId = playId;
    ScoreDares::instance().forgetLink();
    showLink();
}

void setDarePartShown(bool isShown) {
    dare.part->SetActive(isShown);
}

}
