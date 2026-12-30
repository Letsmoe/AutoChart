#include "account_page.hpp"

#include "account.hpp"
#include "autochart/community_levels.hpp"
#include "menu_widgets.hpp"
#include "score_reports.hpp"

#include "bsml/shared/BSML-Lite.hpp"

#include <string>

namespace autochart {
namespace {

constexpr Box headingBox{0, 33, 84, 8};

constexpr Box firstLineBox{0, 24, 88, 7};
constexpr Box secondLineBox{0, 18, 88, 7};
constexpr Box signInBox{0, 9, 36, 8};

constexpr Box codeHintBox{0, 27, 88, 6};
constexpr Box addressBox{0, 21.5f, 88, 7};
constexpr Box codeBox{0, 13, 88, 12};
constexpr Box cancelBox{0, 3, 36, 8};

constexpr Box downloadBox{0, 24.5f, 86, 7};
constexpr Box uploadBox{0, 17, 86, 7};
constexpr Box signOutBox{-26, 9, 32, 8};
constexpr Box leaderboardBox{18, 9, 54, 8};

constexpr Box statusBox{0, 1.5f, 90, 8};

constexpr float headingFontSize = 5.5f;
constexpr float lineFontSize = 4;
constexpr float addressFontSize = 5;
constexpr float codeFontSize = 11;

struct Section {
    UnityW<UnityEngine::GameObject> signedOutPart;
    UnityW<UnityEngine::GameObject> codePart;
    UnityW<UnityEngine::GameObject> signedInPart;
    UnityW<HMUI::CurvedTextMeshPro> headingText;
    UnityW<HMUI::CurvedTextMeshPro> codeText;
    UnityW<HMUI::CurvedTextMeshPro> leaderboardText;
    UnityW<HMUI::CurvedTextMeshPro> statusText;
};

Section section;

void addLine(UnityEngine::Transform* root, const std::string& text, const Box& box) {
    addText(root, lineFontSize, box, activeColor)->set_text(text);
}

void addSwitch(UnityEngine::Transform* root, const char* name, bool SyncSettings::* isOn, const Box& box) {
    const bool isChosen = Account::instance().settings().*isOn;
    auto* toggle = BSML::Lite::CreateToggle(root, name, isChosen, [isOn](bool isChosen) {
        SyncSettings settings = Account::instance().settings();
        settings.*isOn = isChosen;
        Account::instance().setSettings(settings);
    });
    place(toggle->get_transform().cast<UnityEngine::RectTransform>(), box);
}

void addSignedOutPart(UnityEngine::Transform* root) {
    section.signedOutPart = addPart(root, "AutoChartSignedOut");
    UnityEngine::Transform* part = section.signedOutPart->get_transform();
    addLine(part, "Keep your songs and levels", firstLineBox);
    addLine(part, "on " + siteName(), secondLineBox);
    addSmallButton(part, "Sign in", signInBox, [] { Account::instance().signIn(); });
}

void addCodePart(UnityEngine::Transform* root) {
    section.codePart = addPart(root, "AutoChartCode");
    UnityEngine::Transform* part = section.codePart->get_transform();
    addLine(part, "Enter this code on your phone or PC at", codeHintBox);
    addText(part, addressFontSize, addressBox, cyanColor)->set_text(siteName() + "/headset");
    section.codeText = addText(part, codeFontSize, codeBox, activeColor);
    addSmallButton(part, "Cancel", cancelBox, [] { Account::instance().cancelSignIn(); });
}

void addSignedInPart(UnityEngine::Transform* root) {
    section.signedInPart = addPart(root, "AutoChartSignedIn");
    UnityEngine::Transform* part = section.signedInPart->get_transform();
    addSwitch(part, "Download songs and levels", &SyncSettings::isDownloading, downloadBox);
    addSwitch(part, "Save songs and levels to account", &SyncSettings::isUploading, uploadBox);
    addSmallButton(part, "Sign out", signOutBox, [] { Account::instance().signOut(); });
    section.leaderboardText = addText(part, statusFontSize, leaderboardBox, mutedColor);
}

// In two halves, as it is easier to copy.
std::string codeText(const std::string& code) {
    if (code.empty()) {
        return "...";
    }
    const std::size_t half = code.size() / 2;
    return code.substr(0, half) + "-" + code.substr(half);
}

std::string headingText(const Account& account) {
    if (account.isSignedIn()) {
        return account.name();
    }
    return "Your account";
}

}

void buildAccountSection(UnityEngine::Transform* root) {
    section.headingText = addText(root, headingFontSize, headingBox, activeColor);
    // The name comes from the site and is no markup.
    section.headingText->set_richText(false);
    addSignedOutPart(root);
    addCodePart(root);
    addSignedInPart(root);
    section.statusText = addText(root, statusFontSize, statusBox, mutedColor);
    section.statusText->set_richText(false);
    showAccountSection();
}

void showAccountSection() {
    const Account& account = Account::instance();
    section.headingText->set_text(headingText(account));
    section.signedInPart->SetActive(account.isSignedIn());
    section.codePart->SetActive(!account.isSignedIn() && account.isSigningIn());
    section.signedOutPart->SetActive(!account.isSignedIn() && !account.isSigningIn());
    section.codeText->set_text(codeText(account.code()));
    animateAccountSection();
}

void animateAccountSection() {
    section.statusText->set_text(Account::instance().statusText());
    section.leaderboardText->set_text(ScoreReports::instance().statusText());
}

}
