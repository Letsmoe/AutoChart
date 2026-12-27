#pragma once

#include "android_http_client.hpp"
#include "autochart/account_site.hpp"
#include "autochart/level_sync.hpp"
#include "autochart/song_sync.hpp"
#include "job_runner.hpp"

#include <functional>
#include <optional>
#include <string>

namespace autochart {

// The player's account on the site, if they linked one, and the sync of its songs and levels. Asks the site for nothing
// without one. Main thread only.
class Account {
public:
    static Account& instance();

    // Asks the site for a code; the player enters it there.
    void signIn();
    void cancelSignIn();
    // Songs and levels stay where they are.
    void signOut();

    bool isSigningIn() const {
        return isAskingForCode || !shownCode.empty();
    }
    // Empty until the site answered.
    const std::string& code() const {
        return shownCode;
    }
    bool isSignedIn() const {
        return linked.has_value();
    }
    // Empty without an account.
    std::string name() const;
    // Empty without an account.
    std::string token() const;
    // The site no longer knows this token.
    void endLink(const std::string& unlinkedToken);

    const SyncSettings& settings() const {
        return syncSettings;
    }
    void setSettings(const SyncSettings& settings);
    // How the sync or signing in is going, or how it ended.
    std::string statusText();

    void resume();
    void pause();

    // Called when anything above changed.
    std::function<void()> onChanged;

private:
    Account();

    void showCode(const std::string& code);
    void finishSignIn(const std::optional<LinkedAccount>& account, JobOutcome outcome, const std::string& text);
    void forget();
    void startSync();
    void finishSync(const std::string& token, const SyncResult& result, bool isUnlinked, JobOutcome outcome, const std::string& text);
    void syncLater();
    void notify();

    AndroidHttpClient client;
    AccountSite site{client};
    JobRunner linker;
    JobRunner syncer;
    JobRunner unlinker;

    std::optional<LinkedAccount> linked;
    SyncSettings syncSettings;
    std::string shownCode;
    std::string lastText;
    bool isAskingForCode = false;
    bool isPaused = true;
    // Whether the next sync is scheduled.
    bool isSyncAwaited = false;
};

}
