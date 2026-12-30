#include "friends_page.hpp"

#include "account.hpp"
#include "autochart/song_library.hpp"
#include "card_list.hpp"
#include "community_library.hpp"
#include "friend_library.hpp"
#include "ghost_race.hpp"
#include "level_player.hpp"
#include "menu_widgets.hpp"
#include "paths.hpp"
#include "player_picture_file.hpp"
#include "race_page.hpp"
#include "raced_play.hpp"
#include "song_preview.hpp"

#include "bsml/shared/BSML-Lite.hpp"

#include <algorithm>
#include <cmath>
#include <vector>

namespace autochart {
namespace {

constexpr Box detailBox{37, -8, 62, 7.5f};
constexpr Box mapperBox{37, -12.5f, 62, 7.5f};
constexpr Box licenceBox{37, -16.5f, 62, 7.5f};
constexpr Box statusBox{37, -19.5f, 62, 7.5f};
constexpr Box secondButtonBox{37, -35, 30, 6.5f};
constexpr Box removeBox{37, -35.8f, 30, 6.5f};
constexpr Box stepBox{37, -19.5f, 62, 8};
constexpr Box progressBox{37, -24, 56, 1.8f};
constexpr Box cancelBox{37, -32, 26, 7};

constexpr float smallFontSize = 3.2f;

enum class RowKind { Request, Friend, Player, Status, Retry };

// A line of the list, and what the card shows when it is selected.
struct Row {
    RowKind kind = RowKind::Status;
    std::string title;
    std::string detail;
    // Of the player or friend.
    std::string playerId = "";
    Relation relation = Relation::None;
};

struct Card {
    UnityW<UnityEngine::GameObject> part;

    // A friend with their scores.
    UnityW<UnityEngine::GameObject> friendPart;
    CardHeader friendHeader;
    CardList playList;
    UnityW<UnityEngine::UI::Button> removeButton;

    // Anybody else, or a level.
    UnityW<UnityEngine::GameObject> plainPart;
    // The buttons that only a level has.
    UnityW<UnityEngine::GameObject> levelPart;
    UnityW<HMUI::CurvedTextMeshPro> opponentText;
    UnityW<UnityEngine::GameObject> downloadPart;

    UnityW<HMUI::ImageView> cover;
    UnityW<HMUI::CurvedTextMeshPro> titleText;
    UnityW<HMUI::CurvedTextMeshPro> subtitleText;
    UnityW<HMUI::CurvedTextMeshPro> detailText;
    UnityW<HMUI::CurvedTextMeshPro> mapperText;
    UnityW<HMUI::CurvedTextMeshPro> licenceText;
    UnityW<HMUI::CurvedTextMeshPro> statusText;
    UnityW<UnityEngine::UI::Button> mainButton;
    UnityW<UnityEngine::UI::Button> secondButton;

    UnityW<HMUI::CurvedTextMeshPro> stepText;
    ProgressBar progressBar;
};

struct Button {
    std::string text;
    std::function<void()> onClick;
};

Card card;
std::vector<Row> listedRows;
std::optional<Row> selected;
// The friend whose scores were asked for last.
std::string openFriendId;
// The level that takes the selected friend's place on the card.
std::optional<FriendPlay> openPlay;
// Whether the player chooses whom to race on it.
bool isRaceOpen = false;
// The friend becomes the opponent on the opened level as soon as the site has told whom one may race there.
bool isOpponentAwaited = false;
// The level starts then.
bool isStartAwaited = false;
// What the two buttons do now.
std::function<void()> mainAction;
std::function<void()> secondAction;
// Removing a friend takes a second press.
bool isRemovalAsked = false;
// The folder of the level that starts once it is downloaded.
std::filesystem::path awaitedFolder;
std::string notice;

FriendLibrary& friends() {
    return FriendLibrary::instance();
}

CommunityLibrary& library() {
    return CommunityLibrary::instance();
}

bool isSame(const Row& row, const Row& other) {
    return row.kind == other.kind && row.playerId == other.playerId;
}

// Null until the site has sent it.
const FriendList* friendList() {
    if (!friends().list() || !*friends().list()) {
        return nullptr;
    }
    return &**friends().list();
}

const Friend* findFriend(const std::string& id) {
    const FriendList* list = friendList();
    if (!list) {
        return nullptr;
    }
    const auto found = std::ranges::find(list->friends, id, &Friend::id);
    if (found == list->friends.end()) {
        return nullptr;
    }
    return &*found;
}

Row friendRow(const Friend& person) {
    return {
        .kind = RowKind::Friend, .title = person.name, .detail = friendText(person), .playerId = person.id, .relation = Relation::Friends};
}

Row statusRow(const std::string& title, const std::string& detail) {
    return {.kind = RowKind::Status, .title = title, .detail = detail};
}

// Empty once the friends are there.
std::optional<Row> listStateRow() {
    if (friendList()) {
        return std::nullopt;
    }
    if (friends().isListing()) {
        return statusRow("Loading friends", "");
    }
    if (!friends().listFailure().empty()) {
        return Row{.kind = RowKind::Retry, .title = "Tap to try again", .detail = friends().listFailure()};
    }
    return statusRow("Friends are not available", siteName() + " does not offer them yet");
}

void addOverview(std::vector<Row>& rows) {
    if (const std::optional<Row> state = listStateRow()) {
        rows.push_back(*state);
        return;
    }
    const FriendList* list = friendList();
    for (const FriendRequest& request : list->requests) {
        rows.push_back({.kind = RowKind::Request,
                        .title = request.name,
                        .detail = relationText(Relation::Received),
                        .playerId = request.id,
                        .relation = Relation::Received});
    }
    std::ranges::transform(list->friends, std::back_inserter(rows), friendRow);
    if (rows.empty()) {
        rows.push_back(statusRow("No friends yet", "Search for a name"));
    }
}

bool isSearchedFriend(const Friend& person) {
    return missingWords(person.name, friends().searchedName()) == 0;
}

void addSearchedFriends(std::vector<Row>& rows) {
    const FriendList* list = friendList();
    if (!list) {
        return;
    }
    for (const Friend& person : list->friends) {
        if (isSearchedFriend(person)) {
            rows.push_back(friendRow(person));
        }
    }
}

void addSearchResults(std::vector<Row>& rows) {
    addSearchedFriends(rows);
    for (const FoundPlayer& player : friends().found()) {
        if (!findFriend(player.id)) {
            rows.push_back({.kind = RowKind::Player,
                            .title = player.name,
                            .detail = relationText(player.relation),
                            .playerId = player.id,
                            .relation = player.relation});
        }
    }
    if (friends().isSearching()) {
        rows.push_back(statusRow("Searching", ""));
        return;
    }
    if (!friends().searchFailure().empty()) {
        rows.push_back(statusRow("Search failed", friends().searchFailure()));
        return;
    }
    if (rows.empty()) {
        rows.push_back(statusRow("Nobody found", "Try another name"));
    }
}

std::vector<Row> currentRows() {
    std::vector<Row> rows;
    if (!Account::instance().isSignedIn()) {
        rows.push_back(statusRow("Your friends", "Link an account first"));
        return rows;
    }
    // A search is for all players.
    if (!friends().searchedName().empty()) {
        addSearchResults(rows);
        return rows;
    }
    addOverview(rows);
    return rows;
}

// The selected row as it is listed now, or the first one that can be selected.
void followSelection() {
    const auto isSelected = [](const Row& row) { return selected && isSame(row, *selected); };
    if (const auto row = std::ranges::find_if(listedRows, isSelected); row != listedRows.end()) {
        selected = *row;
        return;
    }
    const auto hasCard = [](const Row& row) { return row.kind == RowKind::Request || row.kind == RowKind::Friend; };
    const auto first = std::ranges::find_if(listedRows, hasCard);
    selected.reset();
    openPlay.reset();
    isRaceOpen = false;
    isOpponentAwaited = false;
    isRemovalAsked = false;
    if (first != listedRows.end()) {
        selected = *first;
    }
}

bool isFriendSelected() {
    return selected && selected->kind == RowKind::Friend;
}

void loadSelectedFriend() {
    openFriendId = selected->playerId;
    friends().openFriend(openFriendId);
}

// The scores of the friend on the card, once.
void followFriend() {
    if (!isFriendSelected()) {
        openFriendId.clear();
        return;
    }
    if (openFriendId != selected->playerId) {
        loadSelectedFriend();
    }
}

std::vector<FriendPlay> selectedPlays() {
    if (!isFriendSelected() || !friends().plays()) {
        return {};
    }
    return shownPlays(*friends().plays());
}

std::string personName(const Row& row) {
    if (const Friend* person = findFriend(row.playerId)) {
        return person->name;
    }
    return row.title;
}

std::filesystem::path rowCover(const Row& row) {
    if (row.playerId.empty()) {
        return paths::defaultCover;
    }
    return playerPictureFile(personName(row), row.playerId);
}

std::vector<CommunityLevel> shownLevels() {
    std::vector<CommunityLevel> levels;
    std::ranges::transform(selectedPlays(), std::back_inserter(levels), &FriendPlay::level);
    return levels;
}

void showButton(UnityEngine::UI::Button* shown, std::function<void()>& action, const Button& button) {
    shown->get_gameObject()->SetActive(!button.text.empty());
    action = button.onClick;
    if (!button.text.empty()) {
        BSML::Lite::SetButtonText(shown, button.text);
    }
}

void showButtons(const Button& main, const Button& second) {
    showButton(card.mainButton, mainAction, main);
    showButton(card.secondButton, secondAction, second);
}

// Takes everything off the card but its picture and title.
void showPlainCard(const std::string& title, const std::string& subtitle, const std::filesystem::path& cover) {
    card.friendPart->SetActive(false);
    card.plainPart->SetActive(true);
    card.cover->set_sprite(loadSprite(cover));
    card.titleText->set_text(title);
    card.subtitleText->set_text(subtitle);
    card.detailText->set_text("");
    card.mapperText->set_text("");
    card.licenceText->set_text("");
    card.statusText->set_text("");
    card.levelPart->SetActive(false);
    card.downloadPart->SetActive(false);
    showButtons({}, {});
}

void showSignedOutCard() {
    const Account& account = Account::instance();
    showPlainCard("Friends", "Link an account to see your friends", paths::defaultCover);
    if (account.isSigningIn()) {
        card.statusText->set_text("Enter the code shown on the left");
        return;
    }
    showButtons({.text = "Sign in", .onClick = [] { Account::instance().signIn(); }}, {});
}

void answerWith(FriendAction action) {
    if (selected) {
        friends().act(selected->playerId, action);
    }
}

void askOrRemove() {
    if (!isRemovalAsked) {
        isRemovalAsked = true;
        showFriendsCard();
        return;
    }
    isRemovalAsked = false;
    answerWith(FriendAction::Remove);
}

void showPersonButtons(const Row& row) {
    if (friends().isActing()) {
        card.statusText->set_text("One moment");
        return;
    }
    card.statusText->set_text(friends().actionFailure());
    if (row.relation == Relation::Received) {
        showButtons({.text = "Accept", .onClick = [] { answerWith(FriendAction::Accept); }},
                    {.text = "Decline", .onClick = [] { answerWith(FriendAction::Decline); }});
        return;
    }
    if (row.relation == Relation::None) {
        showButtons({.text = "Add friend", .onClick = [] { answerWith(FriendAction::Add); }}, {});
        return;
    }
}

void showPersonCard(const Row& row) {
    showPlainCard(personName(row), relationText(row.relation), rowCover(row));
    showPersonButtons(row);
}

std::string friendState() {
    if (friends().isActing()) {
        return "One moment";
    }
    if (friends().isLoadingPlays() && !friends().plays()) {
        return "Loading scores";
    }
    return friends().actionFailure();
}

bool hasLoadingFailed() {
    return !friends().playsFailure().empty();
}

std::vector<CardRow> playRows(const std::string& friendName) {
    std::vector<CardRow> rows;
    for (const FriendPlay& play : selectedPlays()) {
        rows.push_back({.title = play.level.title, .detail = friendPlayText(play, friendName), .cover = library().cover(play.level)});
    }
    if (hasLoadingFailed()) {
        rows.push_back({.title = "Tap to try again", .detail = friends().playsFailure(), .cover = paths::defaultCover});
    }
    return rows;
}

void showFriendCard(const Friend& person) {
    card.plainPart->SetActive(false);
    card.friendPart->SetActive(true);
    card.friendHeader.show(playerPictureFile(person.name, person.id), person.name, friendText(person), friendState());
    card.playList.show(person.id, playRows(person.name));
    std::string removal = "Remove friend";
    if (isRemovalAsked) {
        removal = "Really remove?";
    }
    BSML::Lite::SetButtonText(card.removeButton, removal);
}

void playPreview() {
    if (!openPlay) {
        SongPreview::instance().stop();
        return;
    }
    if (const std::optional<std::filesystem::path> song = library().songFile(openPlay->level)) {
        SongPreview::instance().play(*song);
        return;
    }
    SongPreview::instance().stop();
}

void openPlayRow(int index) {
    const std::vector<FriendPlay> plays = selectedPlays();
    if (index < 0 || index >= static_cast<int>(plays.size())) {
        loadSelectedFriend();
        showFriendsCard();
        return;
    }
    openPlay = plays[index];
    isOpponentAwaited = true;
    isStartAwaited = false;
    GhostRace::instance().loadChoices(openPlay->level, openPlay->difficulty);
    isRemovalAsked = false;
    notice.clear();
    playPreview();
    showFriendsCard();
}

void closeRace() {
    isRaceOpen = false;
    showFriendsCard();
}

void openRace() {
    isRaceOpen = true;
    notice.clear();
    openRacePage(openPlay->level, openPlay->difficulty, closeRace);
    showFriendsCard();
}

void closePlay() {
    openPlay.reset();
    isRaceOpen = false;
    isOpponentAwaited = false;
    notice.clear();
    awaitedFolder.clear();
    playPreview();
    showFriendsCard();
}

void showNotice(const std::string& text) {
    notice = text;
    if (card.part && card.part->get_activeSelf()) {
        showFriendsCard();
    }
}

void playShown(const FriendPlay& play) {
    notice.clear();
    awaitedFolder.clear();
    if (isOpponentAwaited) {
        isStartAwaited = true;
        showNotice("Loading the ghost");
        return;
    }
    playAgainstGhost(play.level, play.difficulty, showNotice);
}

// Without an answer or a replay of the friend, nobody is raced.
void chooseFriendAsOpponent() {
    const std::optional<RaceChoices> choices = GhostRace::instance().choices();
    if (!choices && GhostRace::instance().failure().empty()) {
        return;
    }
    isOpponentAwaited = false;
    if (choices) {
        const auto opponent = std::ranges::find(choices->friends, personName(*selected), &RaceOpponent::playerName);
        if (opponent != choices->friends.end()) {
            GhostRace::instance().choose(openPlay->level, openPlay->difficulty, *opponent);
        }
    }
    if (isStartAwaited) {
        isStartAwaited = false;
        playShown(*openPlay);
    }
}

// One press downloads the level and starts it.
void openSelectedLevel() {
    if (!openPlay) {
        return;
    }
    // Showing it can replace openPlay. NOLINTNEXTLINE(performance-unnecessary-copy-initialization)
    const FriendPlay play = *openPlay;
    if (library().isInstalled(play.level)) {
        playShown(play);
        return;
    }
    notice.clear();
    awaitedFolder = library().levelFolder(play.level);
    library().download(play.level);
}

void cancelDownload() {
    awaitedFolder.clear();
    if (openPlay) {
        library().cancelDownload(openPlay->level);
    }
}

std::string levelStatus(const FriendPlay& play) {
    if (!notice.empty()) {
        return notice;
    }
    if (const std::string failure = library().downloadFailure(play.level); !failure.empty()) {
        return failure;
    }
    if (library().isInstalled(play.level)) {
        return scoreText(library().levelFolder(play.level), play.difficulty);
    }
    return "";
}

void showPlayCard(const FriendPlay& play) {
    showPlainCard(play.level.title, play.level.artist, library().cover(play.level));
    card.levelPart->SetActive(true);
    card.opponentText->set_text(opponentText(play.level, play.difficulty));
    card.detailText->set_text(friendPlayText(play, personName(*selected)));
    card.mapperText->set_text(mapperText(play.level));
    card.licenceText->set_text(licenceText(play.level));
    if (library().isDownloading(play.level)) {
        card.downloadPart->SetActive(true);
        return;
    }
    card.statusText->set_text(levelStatus(play));
    std::string action = "Download and play";
    if (library().isInstalled(play.level)) {
        action = "Play";
    }
    showButtons({.text = action, .onClick = openSelectedLevel}, {});
}

void startAwaitedLevel() {
    if (awaitedFolder.empty() || !openPlay) {
        return;
    }
    // Showing it can replace openPlay. NOLINTNEXTLINE(performance-unnecessary-copy-initialization)
    const FriendPlay play = *openPlay;
    const bool isAwaited = library().levelFolder(play.level) == awaitedFolder;
    if (isAwaited && library().isInstalled(play.level) && !library().isDownloading(play.level)) {
        playShown(play);
    }
}

void select(const Row& row) {
    selected = row;
    openPlay.reset();
    isRaceOpen = false;
    isOpponentAwaited = false;
    isRemovalAsked = false;
    notice.clear();
    awaitedFolder.clear();
}

void addTexts(UnityEngine::Transform* part) {
    card.titleText = addText(part, titleFontSize, titleBox, activeColor);
    card.subtitleText = addText(part, artistFontSize, artistBox, cyanColor);
    card.detailText = addText(part, statusFontSize, detailBox, activeColor);
    card.mapperText = addText(part, smallFontSize, mapperBox, mutedColor);
    card.licenceText = addText(part, smallFontSize, licenceBox, mutedColor);
    card.statusText = addText(part, statusFontSize, statusBox, mutedColor);
    // Names and titles come from the site and are no markup.
    card.titleText->set_richText(false);
    card.subtitleText->set_richText(false);
    card.detailText->set_richText(false);
}

void addButtons(UnityEngine::Transform* part) {
    card.mainButton = addMainButton(part, "Play", [] {
        if (mainAction) {
            mainAction();
        }
    });
    card.secondButton = BSML::Lite::CreateUIButton(part, "Remove", {secondButtonBox.x, secondButtonBox.y},
                                                   {secondButtonBox.width, secondButtonBox.height}, [] {
                                                       if (secondAction) {
                                                           secondAction();
                                                       }
                                                   });
    place(card.secondButton, secondButtonBox);
}

void addDownloadPart(UnityEngine::Transform* root) {
    card.downloadPart = addPart(root, "AutoChartFriendDownload");
    UnityEngine::Transform* part = card.downloadPart->get_transform();
    card.stepText = addText(part, artistFontSize, stepBox, activeColor);
    card.progressBar = addProgressBar(part, progressBox);
    addSmallButton(part, "Cancel", cancelBox, cancelDownload);
}

void addFriendPart(UnityEngine::Transform* root) {
    card.friendPart = addPart(root, "AutoChartFriend");
    UnityEngine::Transform* part = card.friendPart->get_transform();
    card.friendHeader.build(part);
    card.playList.build(part, openPlayRow);
    card.removeButton = addSmallButton(part, "Remove friend", removeBox, askOrRemove);
}

void addLevelPart(UnityEngine::Transform* root) {
    card.levelPart = addPart(root, "AutoChartFriendLevel");
    UnityEngine::Transform* part = card.levelPart->get_transform();
    addSmallButton(part, "Race", cardRaceBox, openRace);
    card.opponentText = addText(part, smallFontSize, cardOpponentBox, mutedColor);
    card.opponentText->set_richText(false);
    addSmallButton(part, "Back", cardBackBox, closePlay);
}

void addPlainPart(UnityEngine::Transform* root) {
    card.plainPart = addPart(root, "AutoChartFriendPlain");
    UnityEngine::Transform* part = card.plainPart->get_transform();
    card.cover = addImage(part, loadSprite(paths::defaultCover), coverBox, activeColor);
    addTexts(part);
    addButtons(part);
    addLevelPart(part);
    addDownloadPart(part);
}

}

void buildFriendsCard(UnityEngine::Transform* root) {
    card.part = addPart(root, "AutoChartFriends");
    UnityEngine::Transform* part = card.part->get_transform();
    addPlainPart(part);
    addFriendPart(part);
    card.part->SetActive(false);
}

void showFriendsCard() {
    card.part->SetActive(true);
    setRacePageShown(isRaceOpen);
    if (!Account::instance().isSignedIn()) {
        showSignedOutCard();
        return;
    }
    if (!selected) {
        showPlainCard("Friends", "", paths::defaultCover);
        return;
    }
    if (isRaceOpen) {
        card.plainPart->SetActive(false);
        card.friendPart->SetActive(false);
        showRacePage();
        return;
    }
    if (openPlay) {
        showPlayCard(*openPlay);
        startAwaitedLevel();
        return;
    }
    if (const Friend* person = findFriend(selected->playerId)) {
        showFriendCard(*person);
        return;
    }
    showPersonCard(*selected);
}

void hideFriendsCard() {
    awaitedFolder.clear();
    isStartAwaited = false;
    isOpponentAwaited = false;
    if (card.part->get_activeSelf()) {
        setRacePageShown(false);
    }
    card.part->SetActive(false);
}

void showFriendsRaceChange() {
    if (!card.part || !card.part->get_activeSelf()) {
        return;
    }
    if (isOpponentAwaited && openPlay) {
        chooseFriendAsOpponent();
    }
    const std::string& failure = GhostRace::instance().failure();
    if (!isRaceOpen && !failure.empty()) {
        notice = failure;
    }
    showFriendsCard();
}

void clearFriendsNotice() {
    notice.clear();
    awaitedFolder.clear();
    isRemovalAsked = false;
}

void animateFriendsCard() {
    if (!openPlay || !library().isDownloading(openPlay->level)) {
        return;
    }
    const double progress = library().downloadProgress(openPlay->level);
    card.progressBar.show(static_cast<float>(progress));
    card.stepText->set_text("Downloading, " + std::to_string(std::lround(progress * 100)) + "%");
}

void searchFriends(const std::string& name) {
    friends().refresh();
    friends().search(name);
}

ListW<BSML::CustomCellInfo*> friendRows() {
    listedRows = currentRows();
    followSelection();
    followFriend();
    auto rows = ListW<BSML::CustomCellInfo*>::New();
    for (const Row& row : listedRows) {
        rows->Add(BSML::CustomCellInfo::construct(row.title, row.detail, loadSprite(rowCover(row))));
    }
    library().showCovers(shownLevels());
    return rows;
}

std::optional<int> selectedFriendRow() {
    if (!selected) {
        return std::nullopt;
    }
    const auto row = std::ranges::find_if(listedRows, [](const Row& listed) { return isSame(listed, *selected); });
    if (row == listedRows.end()) {
        return std::nullopt;
    }
    return static_cast<int>(row - listedRows.begin());
}

void selectFriendRow(int index) {
    if (index < 0 || index >= static_cast<int>(listedRows.size())) {
        return;
    }
    // Selecting can replace listedRows. NOLINTNEXTLINE(performance-unnecessary-copy-initialization)
    const Row row = listedRows.at(index);
    if (row.kind == RowKind::Status) {
        return;
    }
    if (row.kind == RowKind::Retry) {
        friends().refresh();
        return;
    }
    select(row);
    SongPreview::instance().stop();
    if (isFriendSelected()) {
        loadSelectedFriend();
    }
    showFriendsCard();
}

}
