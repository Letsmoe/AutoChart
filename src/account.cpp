#include "account.hpp"

#include "autochart/errors.hpp"
#include "importer.hpp"
#include "main.hpp"
#include "paths.hpp"
#include "playlist_library.hpp"
#include "score_reports.hpp"

#include "bsml/shared/BSML/MainThreadScheduler.hpp"
#include "songcore/shared/SongCore.hpp"

#include <chrono>
#include <fstream>
#include <memory>
#include <thread>

namespace autochart {
namespace {

// While the menus are open, so that a song added on the site comes soon.
constexpr float secondsBetweenSyncs = 60;

constexpr const char* withoutDownload = "no download";
constexpr const char* withUpload = "save to account";

std::optional<LinkedAccount> savedAccount() {
    std::ifstream file(paths::accountFile);
    LinkedAccount account;
    std::getline(file, account.token);
    std::getline(file, account.name);
    if (account.token.empty()) {
        return std::nullopt;
    }
    return account;
}

void saveAccount(const LinkedAccount& account) {
    std::error_code failure;
    std::filesystem::create_directories(paths::accountFile.parent_path(), failure);
    std::ofstream(paths::accountFile) << account.token << '\n' << account.name << '\n';
}

SyncSettings savedSettings() {
    SyncSettings settings;
    std::ifstream file(paths::syncSetting);
    for (std::string line; std::getline(file, line);) {
        if (line == withoutDownload) {
            settings.isDownloading = false;
        }
        if (line == withUpload) {
            settings.isUploading = true;
        }
    }
    return settings;
}

void saveSettings(const SyncSettings& settings) {
    std::ofstream file(paths::syncSetting);
    if (!settings.isDownloading) {
        file << withoutDownload << '\n';
    }
    if (settings.isUploading) {
        file << withUpload << '\n';
    }
}

void waitFor(int seconds, const CancellationToken& cancellation) {
    constexpr std::chrono::milliseconds step{200};
    const auto end = std::chrono::steady_clock::now() + std::chrono::seconds(seconds);
    while (std::chrono::steady_clock::now() < end) {
        cancellation.throwIfCancelled();
        std::this_thread::sleep_for(step);
    }
}

// The site tells when the code has expired.
LinkedAccount waitForPlayer(AccountSite& site, const HeadsetLink& link, const CancellationToken& cancellation) {
    while (true) {
        waitFor(link.secondsBetweenQuestions, cancellation);
        if (std::optional<LinkedAccount> account = site.claimLink(link, cancellation)) {
            return *account;
        }
    }
}

struct SyncEnding {
    SyncResult result;
    bool isUnlinked = false;
};

std::string runSync(AccountSite& site, const std::string& token, const SyncSettings& settings, const std::filesystem::path& levelsRoot,
                    SyncEnding& ending, const CancellationToken& cancellation, const ProgressCallback& reportProgress) {
    const SyncPlaces places{
        .songs =
            {
                .downloads = paths::accountSongDirectory,
                .songs = paths::songFolders(),
                .journal = paths::syncJournal,
            },
        .levels =
            {
                .levels = levelsRoot,
                .journals = paths::siteDirectory,
                .temporary = paths::syncedLevelDirectory,
                .importJournal = paths::uploadedImportJournal,
            },
    };
    try {
        syncAccount(site, token, settings, places, ending.result, cancellation, [&](const std::string& step) { reportProgress(step, 0); });
    } catch (const AccountUnlinked&) {
        ending.isUnlinked = true;
        throw;
    }
    return syncText(ending.result, settings);
}

}

Account& Account::instance() {
    static Account account;
    return account;
}

Account::Account() : linked(savedAccount()), syncSettings(savedSettings()) {}

std::string Account::name() const {
    if (!linked) {
        return "";
    }
    return linked->name;
}

std::string Account::token() const {
    if (!linked) {
        return "";
    }
    return linked->token;
}

void Account::endLink(const std::string& unlinkedToken) {
    if (token() == unlinkedToken) {
        forget();
        notify();
    }
}

std::string Account::statusText() {
    const JobStatus status = syncer.status();
    if (status.isRunning) {
        return status.text;
    }
    if (linked && !syncSettings.isDownloading && !syncSettings.isUploading) {
        return syncText({}, syncSettings);
    }
    return lastText;
}

void Account::signIn() {
    const auto account = std::make_shared<std::optional<LinkedAccount>>();
    const bool isStarted = linker.start(
        [this, account](const CancellationToken& cancellation, const ProgressCallback&) {
            const HeadsetLink link = site.startLink(cancellation);
            BSML::MainThreadScheduler::Schedule([this, code = link.code] { showCode(code); });
            *account = waitForPlayer(site, link, cancellation);
            return std::string();
        },
        [this, account](JobOutcome outcome, const std::string& text) { finishSignIn(*account, outcome, text); });
    if (!isStarted) {
        return;
    }
    isAskingForCode = true;
    lastText.clear();
    notify();
}

void Account::showCode(const std::string& code) {
    if (!isAskingForCode) {
        return;
    }
    shownCode = code;
    notify();
}

void Account::cancelSignIn() {
    linker.cancel();
}

void Account::finishSignIn(const std::optional<LinkedAccount>& account, JobOutcome outcome, const std::string& text) {
    isAskingForCode = false;
    shownCode.clear();
    lastText.clear();
    if (outcome == JobOutcome::Failed) {
        lastText = text;
    }
    // The player may have entered the code just before cancelling; the link counts then.
    if (account) {
        logger.info("Linked to an account");
        linked = account;
        saveAccount(*account);
        startSync();
        ScoreReports::instance().start();
        PlaylistLibrary::instance().refresh();
    }
    notify();
}

void Account::signOut() {
    if (!linked) {
        return;
    }
    // Without a connection the player can still unlink the headset on the site.
    unlinker.start(
        [this, token = linked->token](const CancellationToken& cancellation, const ProgressCallback&) {
            site.unlink(token, cancellation);
            return std::string();
        },
        [](JobOutcome, const std::string&) {});
    forget();
    lastText.clear();
    notify();
}

// Another account starts anew with the headset's songs.
void Account::forget() {
    syncer.cancel();
    linked.reset();
    ScoreReports::instance().forget();
    PlaylistLibrary::instance().clear();
    std::error_code failure;
    std::filesystem::remove(paths::accountFile, failure);
    std::filesystem::remove(paths::syncJournal, failure);
}

void Account::setSettings(const SyncSettings& settings) {
    syncSettings = settings;
    saveSettings(settings);
    lastText.clear();
    if (syncer.status().isRunning) {
        // Its end starts the next one.
        syncer.cancel();
        return;
    }
    startSync();
    notify();
}

void Account::startSync() {
    if (isPaused || !linked || (!syncSettings.isDownloading && !syncSettings.isUploading)) {
        return;
    }
    const auto ending = std::make_shared<SyncEnding>();
    const std::filesystem::path levelsRoot(SongCore::API::Loading::GetPreferredCustomLevelPath());
    syncer.start(
        [this, ending, levelsRoot, token = linked->token, settings = syncSettings](const CancellationToken& cancellation,
                                                                                   const ProgressCallback& reportProgress) {
            return runSync(site, token, settings, levelsRoot, *ending, cancellation, reportProgress);
        },
        [this, ending, token = linked->token](JobOutcome outcome, const std::string& text) {
            finishSync(token, ending->result, ending->isUnlinked, outcome, text);
        });
}

void Account::finishSync(const std::string& token, const SyncResult& result, bool isUnlinked, JobOutcome outcome, const std::string& text) {
    const bool isSameAccount = linked && linked->token == token;
    if (isUnlinked && isSameAccount) {
        forget();
    }
    if (result.levelsDownloaded > 0) {
        Importer::instance().loadAddedLevel();
    }
    if (result.downloaded > 0 || result.levelsDownloaded > 0) {
        Importer::instance().rescan();
        Importer::instance().continueQueue();
    }
    if (outcome == JobOutcome::Cancelled) {
        startSync();
        notify();
        return;
    }
    lastText = text;
    syncLater();
    notify();
}

void Account::syncLater() {
    if (isSyncAwaited) {
        return;
    }
    isSyncAwaited = true;
    BSML::MainThreadScheduler::ScheduleAfterTime(secondsBetweenSyncs, [this] {
        isSyncAwaited = false;
        startSync();
    });
}

void Account::resume() {
    const bool wasPaused = isPaused;
    isPaused = false;
    if (wasPaused) {
        startSync();
    }
}

void Account::pause() {
    isPaused = true;
    linker.cancel();
    syncer.cancel();
}

void Account::notify() {
    if (onChanged) {
        onChanged();
    }
}

}
