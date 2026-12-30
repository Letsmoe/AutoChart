#include "friend_library.hpp"

#include "account.hpp"

#include "bsml/shared/BSML/MainThreadScheduler.hpp"

namespace autochart {
namespace {

constexpr float typingPauseSeconds = 0.7f;
constexpr std::chrono::minutes listLifetime{1};

}

FriendLibrary& FriendLibrary::instance() {
    static FriendLibrary library;
    return library;
}

FriendLibrary::FriendLibrary() {
    lister.onAnswered = [this] { notify(); };
    playLoader.onAnswered = [this] { notify(); };
    finder.onAnswered = [this] { notify(); };
    actor.onAnswered = [this] { finishAction(); };
}

bool FriendLibrary::followAccount() {
    const std::string token = Account::instance().token();
    if (token == accountToken) {
        return !token.empty();
    }
    accountToken = token;
    listedAt.reset();
    openedId.clear();
    askedName.clear();
    lister.forget();
    playLoader.forget();
    finder.forget();
    actor.forget();
    return !token.empty();
}

void FriendLibrary::refresh() {
    if (!followAccount()) {
        return;
    }
    const bool isFresh = listedAt && Clock::now() - *listedAt < listLifetime;
    const bool hasFailed = !lister.failure().empty();
    if (lister.isOpen() || (isFresh && !hasFailed)) {
        return;
    }
    askList();
}

void FriendLibrary::askList() {
    listedAt = Clock::now();
    lister.ask(accountToken,
               [this](const std::string& token, const CancellationToken& cancellation) { return site.list(token, cancellation); });
    notify();
}

void FriendLibrary::openFriend(const std::string& friendId) {
    if (!followAccount()) {
        return;
    }
    // Another friend's plays must not show meanwhile.
    if (openedId != friendId) {
        playLoader.forget();
    }
    openedId = friendId;
    playLoader.ask(accountToken, [this, friendId](const std::string& token, const CancellationToken& cancellation) {
        return site.plays(token, friendId, cancellation);
    });
}

void FriendLibrary::search(const std::string& name) {
    if (!followAccount() || name == wantedName) {
        return;
    }
    wantedName = name;
    finder.forget();
    askedName.clear();
    notify();
    BSML::MainThreadScheduler::ScheduleAfterTime(typingPauseSeconds, [this, name] {
        if (name == wantedName) {
            askPlayers();
        }
    });
}

void FriendLibrary::askPlayers() {
    if (wantedName.empty() || !followAccount()) {
        return;
    }
    askedName = wantedName;
    finder.ask(accountToken, [this, name = wantedName](const std::string& token, const CancellationToken& cancellation) {
        return site.find(token, name, cancellation);
    });
    notify();
}

std::vector<FoundPlayer> FriendLibrary::found() const {
    if (!finder.answer()) {
        return {};
    }
    return *finder.answer();
}

bool FriendLibrary::isSearching() const {
    const bool isWaiting = !wantedName.empty() && askedName != wantedName;
    return isWaiting || finder.isOpen();
}

void FriendLibrary::act(const std::string& playerId, FriendAction action) {
    if (!followAccount() || actor.isOpen()) {
        return;
    }
    actor.ask(accountToken, [this, playerId, action](const std::string& token, const CancellationToken& cancellation) {
        return site.act(token, playerId, action, cancellation);
    });
    notify();
}

// Also after a failure, as it may come from the list being old.
void FriendLibrary::finishAction() {
    if (followAccount()) {
        askList();
        askPlayers();
    }
    notify();
}

void FriendLibrary::resume() {
    lister.resume();
    playLoader.resume();
    finder.resume();
    actor.resume();
}

// An action is short and was asked for, so it is not stopped.
void FriendLibrary::pause() {
    lister.pause();
    playLoader.pause();
    finder.pause();
}

void FriendLibrary::notify() {
    if (onChanged) {
        onChanged();
    }
}

}
