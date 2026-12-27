#include "saber_page.hpp"

#include "menu_sabers.hpp"
#include "menu_widgets.hpp"
#include "paths.hpp"
#include "saber_library.hpp"
#include "saber_model.hpp"
#include "saber_pictures.hpp"

#include "bsml/shared/BSML-Lite.hpp"
#include "bsml/shared/BSML/Components/ModalColorPicker.hpp"

#include "HMUI/CurvedCanvasSettings.hpp"
#include "UnityEngine/Time.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <memory>
#include <vector>

namespace autochart {
namespace {

constexpr Box aboutBox{37, -8, 62, 8};
constexpr Box colorChoiceBox{26, -15, 36, 6.5f};
constexpr Box leftColorBox{51, -15, 11, 6.5f};
constexpr Box rightColorBox{62, -15, 11, 6.5f};
constexpr Box statusBox{30, -34, 46, 8};
constexpr Box removeBox{60, -34, 16, 6};
constexpr Box stepBox{37, -19, 62, 8};
constexpr Box progressBox{37, -24, 56, 1.8f};
constexpr Box cancelBox{37, -32, 26, 7};

constexpr float aboutFontSize = 3.2f;

// Both sabers cross where other cards have their cover. The panel is in units of about 2 cm.
constexpr float modelScale = 21;
constexpr UnityEngine::Vector2 leftModelPlace{31, 11};
constexpr UnityEngine::Vector2 rightModelPlace{43, 11};
constexpr float modelDistance = 5;
constexpr float modelLean = 32;
constexpr float turnsPerSecond = 0.12f;

struct Row {
    SaberChoice choice;
    std::string title;
    // Who made it, or what it is.
    std::string about;
    // Only for sabers that are not on the headset yet.
    std::optional<SiteSaber> onSite;
};

struct Card {
    UnityW<UnityEngine::GameObject> part;
    UnityW<UnityEngine::GameObject> choicePart;
    UnityW<UnityEngine::GameObject> downloadPart;
    UnityW<UnityEngine::GameObject> colorPart;
    UnityW<UnityEngine::GameObject> removePart;

    UnityW<HMUI::ImageView> cover;
    UnityW<HMUI::CurvedTextMeshPro> titleText;
    UnityW<HMUI::CurvedTextMeshPro> makerText;
    UnityW<HMUI::CurvedTextMeshPro> statusText;
    UnityW<UnityEngine::UI::Button> useButton;
    UnityW<UnityEngine::UI::Button> downloadButton;

    UnityW<HMUI::CurvedTextMeshPro> stepText;
    ProgressBar progressBar;
};

struct ShownPair {
    SaberChoice choice;
    SaberModel left;
    SaberModel right;
};

Card card;
std::vector<Row> rows;
std::string searchText;
std::optional<Row> selected;
std::unique_ptr<ShownPair> shownPair;

SaberLibrary& library() {
    return SaberLibrary::instance();
}

SaberSettings settings() {
    return library().shelf().settings();
}

std::string lowerCase(std::string text) {
    std::ranges::transform(text, text.begin(), [](unsigned char character) { return static_cast<char>(std::tolower(character)); });
    return text;
}

void addRow(const Row& row) {
    if (lowerCase(row.title).contains(lowerCase(searchText))) {
        rows.push_back(row);
    }
}

void collectRows() {
    rows.clear();
    addRow({.choice = {}, .title = "Beat Saber's own", .about = "The sabers of the game", .onSite = std::nullopt});
    addRow({.choice = {SaberSource::Level, ""},
            .title = "The level's choice",
            .about = "What the mapper suggests, else the game's",
            .onSite = std::nullopt});
    for (const OwnSaber& saber : ownSabers) {
        addRow({.choice = {SaberSource::Own, std::string(saber.id)},
                .title = std::string(saber.title),
                .about = std::string(saber.description),
                .onSite = std::nullopt});
    }
    for (const InstalledSaber& saber : library().shelf().installed()) {
        addRow({.choice = {SaberSource::Site, saber.id}, .title = saber.title, .about = "By " + saber.maker, .onSite = std::nullopt});
    }
    // The site has searched already, also in what the title does not show.
    for (const SiteSaber& saber : library().sabers()) {
        if (!library().shelf().isInstalled(saber.id)) {
            rows.push_back({.choice = {SaberSource::Site, saber.id}, .title = saber.title, .about = "By " + saber.maker, .onSite = saber});
        }
    }
}

std::string rowDetail(const Row& row, const SaberChoice& used) {
    if (row.choice == used) {
        return "In use - " + row.about;
    }
    if (!row.onSite) {
        return row.about;
    }
    if (library().isDownloading(row.choice.id)) {
        return "Downloading - " + row.about;
    }
    return "On the site - " + row.about;
}

UnityEngine::Sprite* rowPicture(const Row& row) {
    if (UnityEngine::Sprite* picture = SaberPictures::instance().picture(row.choice)) {
        return picture;
    }
    return loadSprite(paths::defaultCover);
}

// Null when all sabers are listed.
BSML::CustomCellInfo* searchRow() {
    UnityEngine::Sprite* cover = loadSprite(paths::defaultCover);
    if (library().isSearching()) {
        return BSML::CustomCellInfo::construct("Loading sabers", "", cover);
    }
    if (!library().searchFailure().empty()) {
        return BSML::CustomCellInfo::construct("Tap to try again", library().searchFailure(), cover);
    }
    if (library().hasMore()) {
        return BSML::CustomCellInfo::construct("More sabers", "Tap to load them", cover);
    }
    if (rows.empty()) {
        return BSML::CustomCellInfo::construct("Nothing found", "Try another search", cover);
    }
    return nullptr;
}

void hidePair() {
    if (!shownPair) {
        return;
    }
    shownPair->left.destroy();
    shownPair->right.destroy();
    shownPair.reset();
}

// The game bends its panels towards the player when it draws them, so a model has to follow the bend itself.
UnityEngine::Vector3 onBentPanel(const UnityEngine::Vector2& place) {
    UnityW<HMUI::CurvedCanvasSettings> bend = card.part->GetComponentInParent<HMUI::CurvedCanvasSettings*>(true);
    if (!bend || bend->get_radius() <= 0) {
        return {place.x, place.y, 0};
    }
    const float radius = bend->get_radius();
    return {radius * std::sin(place.x / radius), place.y, radius * (std::cos(place.x / radius) - 1)};
}

void placeModel(SaberModel& model, const UnityEngine::Vector2& place) {
    UnityEngine::Vector3 position = onBentPanel(place);
    position.z -= modelDistance;
    model.transform()->set_localPosition(position);
    model.transform()->set_localScale({modelScale, modelScale, modelScale});
    model.drawOverPanel();
}

void colorPair() {
    if (!shownPair) {
        return;
    }
    const SaberColors colors = settings().colors.value_or(usualColors);
    shownPair->left.setColors(colors.left, colors.right);
    shownPair->right.setColors(colors.right, colors.left);
}

void showPair(const SaberChoice& choice) {
    if (shownPair && shownPair->choice == choice && shownPair->left.isAlive()) {
        return;
    }
    hidePair();
    const std::optional<SaberMesh> mesh = library().mesh(choice);
    card.cover->get_gameObject()->SetActive(!mesh.has_value());
    if (!mesh) {
        return;
    }
    UnityEngine::Transform* parent = card.part->get_transform();
    const std::optional<GlowLook> glow = glowOfMenu();
    shownPair = std::make_unique<ShownPair>(
        ShownPair{.choice = choice, .left = SaberModel(*mesh, parent, glow), .right = SaberModel(*mesh, parent, glow)});
    placeModel(shownPair->left, leftModelPlace);
    placeModel(shownPair->right, rightModelPlace);
    colorPair();
}

// The blade points up from the hand; the saber turns around it.
void turnModel(SaberModel& model, float lean) {
    const float turn = UnityEngine::Time::get_time() * turnsPerSecond * 360;
    model.transform()->set_localRotation(
        UnityEngine::Quaternion::op_Multiply(UnityEngine::Quaternion::Euler(-90, 0, 0), UnityEngine::Quaternion::Euler(0, lean, turn)));
    model.follow();
}

std::string statusText(bool isUsed) {
    if (const std::string failure = library().downloadFailure(selected->choice.id); !failure.empty()) {
        return failure;
    }
    if (isUsed) {
        return "You hold this one";
    }
    if (library().isLoadingView(selected->choice.id)) {
        return "Loading the preview";
    }
    if (selected->onSite) {
        return std::to_string(selected->onSite->downloads) + " downloads";
    }
    return "";
}

void useSelected() {
    SaberSettings changed = settings();
    changed.saber = selected->choice;
    library().shelf().setSettings(changed);
    showMenuSabers();
    library().onChanged();
}

void downloadSelected() {
    if (selected->onSite) {
        library().download(*selected->onSite);
    }
}

void removeSelected() {
    SaberSettings changed = settings();
    if (changed.saber == selected->choice) {
        changed.saber = {};
        library().shelf().setSettings(changed);
    }
    library().shelf().remove(selected->choice.id);
    showMenuSabers();
    selected.reset();
    hidePair();
    library().onChanged();
}

void chooseColors(int index) {
    SaberSettings changed = settings();
    changed.colors.reset();
    if (index == 1) {
        changed.colors = SaberColors{};
    }
    library().shelf().setSettings(changed);
    showMenuSabers();
    colorPair();
    showSaberCard();
}

// The change is seen on the model while the player still looks for the colour.
void setColor(Triple SaberColors::* hand, UnityEngine::Color color) {
    SaberSettings changed = settings();
    if (!changed.colors) {
        return;
    }
    (*changed.colors).*hand = {color.r, color.g, color.b};
    library().shelf().setSettings(changed);
    showMenuSabers();
    colorPair();
}

void addColorPicker(UnityEngine::Transform* root, const std::string& name, const Box& box, Triple SaberColors::* hand) {
    const Triple color = settings().colors.value_or(SaberColors{}).*hand;
    const auto change = [hand](UnityEngine::Color chosen) { setColor(hand, chosen); };
    BSML::ModalColorPicker* picker =
        BSML::Lite::CreateColorPickerModal(root, name, {color[0], color[1], color[2], 1}, change, nullptr, change);
    addClickableText(root, name, 3.6f, box, [picker = UnityW<BSML::ModalColorPicker>(picker)] { picker->modalView->Show(); });
}

void addColorChoice(UnityEngine::Transform* root) {
    int choice = 0;
    if (settings().colors) {
        choice = 1;
    }
    addSegments(root, {"Level's colors", "Own colors"}, choice, colorChoiceBox, chooseColors);
    card.colorPart = addPart(root, "AutoChartSaberColors");
    addColorPicker(card.colorPart->get_transform(), "Left", leftColorBox, &SaberColors::left);
    addColorPicker(card.colorPart->get_transform(), "Right", rightColorBox, &SaberColors::right);
}

void addChoicePart(UnityEngine::Transform* root) {
    card.choicePart = addPart(root, "AutoChartSaberChoice");
    UnityEngine::Transform* part = card.choicePart->get_transform();
    addColorChoice(part);
    card.useButton = addMainButton(part, "Use", useSelected);
    card.downloadButton = addMainButton(part, "Download", downloadSelected);
    card.statusText = addText(part, statusFontSize, statusBox, mutedColor);
    card.removePart = addPart(part, "AutoChartSaberRemove");
    addClickableText(card.removePart->get_transform(), "Remove", aboutFontSize, removeBox, removeSelected);
}

void addDownloadPart(UnityEngine::Transform* root) {
    card.downloadPart = addPart(root, "AutoChartSaberDownload");
    UnityEngine::Transform* part = card.downloadPart->get_transform();
    card.stepText = addText(part, artistFontSize, stepBox, activeColor);
    card.progressBar = addProgressBar(part, progressBox);
    addSmallButton(part, "Cancel", cancelBox, [] { library().cancelDownload(); });
}

void selectUsedSaber() {
    const SaberChoice used = settings().saber;
    const auto row = std::ranges::find(rows, used, &Row::choice);
    if (row != rows.end()) {
        selected = *row;
        return;
    }
    if (!rows.empty()) {
        selected = rows.front();
    }
}

// After its download a saber is no longer one of the site.
void refreshSelected() {
    const auto row = std::ranges::find(rows, selected->choice, &Row::choice);
    if (row != rows.end()) {
        selected = *row;
    }
}

}

void buildSaberCard(UnityEngine::Transform* root) {
    card.part = addPart(root, "AutoChartSabers");
    UnityEngine::Transform* part = card.part->get_transform();
    card.cover = addImage(part, loadSprite(paths::defaultCover), coverBox, activeColor);
    card.titleText = addText(part, titleFontSize, titleBox, activeColor);
    card.makerText = addText(part, aboutFontSize, aboutBox, mutedColor);
    addChoicePart(part);
    addDownloadPart(part);
    card.part->SetActive(false);
}

void showSaberCard() {
    if (!selected) {
        return;
    }
    card.part->SetActive(true);
    showPair(selected->choice);
    const SaberSettings current = settings();
    const bool isUsed = current.saber == selected->choice;
    const bool isDownloading = library().isDownloading(selected->choice.id);
    const bool isOnHeadset = !selected->onSite.has_value();
    card.titleText->set_text(selected->title);
    card.makerText->set_text(selected->about);
    card.downloadPart->SetActive(isDownloading);
    card.choicePart->SetActive(!isDownloading);
    card.colorPart->SetActive(current.colors.has_value());
    card.useButton->get_gameObject()->SetActive(isOnHeadset && !isUsed);
    card.downloadButton->get_gameObject()->SetActive(!isOnHeadset);
    card.removePart->SetActive(isOnHeadset && selected->choice.source == SaberSource::Site);
    card.statusText->set_text(statusText(isUsed));
}

void hideSaberCard() {
    card.part->SetActive(false);
}

void animateSaberCard() {
    if (!selected) {
        return;
    }
    if (shownPair && shownPair->left.isAlive()) {
        turnModel(shownPair->left, modelLean);
        turnModel(shownPair->right, -modelLean);
    }
    if (library().isDownloading(selected->choice.id)) {
        const double progress = library().downloadProgress();
        card.progressBar.show(static_cast<float>(progress));
        card.stepText->set_text("Downloading, " + std::to_string(std::lround(progress * 100)) + "%");
    }
}

void searchSabers(const std::string& query) {
    searchText = query;
    library().search(query);
}

ListW<BSML::CustomCellInfo*> saberRows() {
    collectRows();
    if (selected) {
        refreshSelected();
    } else {
        selectUsedSaber();
    }
    const SaberChoice used = settings().saber;
    auto cells = ListW<BSML::CustomCellInfo*>::New();
    for (const Row& row : rows) {
        cells->Add(BSML::CustomCellInfo::construct(row.title, rowDetail(row, used), rowPicture(row)));
    }
    if (BSML::CustomCellInfo* row = searchRow()) {
        cells->Add(row);
    }
    return cells;
}

std::optional<int> selectedSaberRow() {
    if (!selected) {
        return std::nullopt;
    }
    const auto row = std::ranges::find(rows, selected->choice, &Row::choice);
    if (row == rows.end()) {
        return std::nullopt;
    }
    return static_cast<int>(row - rows.begin());
}

void selectSaberRow(int row) {
    if (row < 0) {
        return;
    }
    if (row >= static_cast<int>(rows.size())) {
        library().loadMore();
        return;
    }
    selected = rows.at(static_cast<std::size_t>(row));
    if (selected->onSite) {
        library().loadView(*selected->onSite);
    }
    showSaberCard();
}

}
