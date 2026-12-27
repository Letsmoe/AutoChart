#include "sync_command.hpp"

#include "autochart/import_queue.hpp"
#include "autochart/level_sync.hpp"
#include "curl_client.hpp"

#include <chrono>
#include <fstream>
#include <iostream>
#include <thread>

namespace autochart {
namespace {

std::string linkedToken(AccountSite& site, const std::filesystem::path& accountFile) {
    std::string token;
    std::getline(std::ifstream(accountFile), token);
    if (!token.empty()) {
        return token;
    }
    const HeadsetLink link = site.startLink(CancellationToken());
    std::cout << "Code: " << link.code << '\n' << std::flush;
    while (true) {
        std::this_thread::sleep_for(std::chrono::seconds(link.secondsBetweenQuestions));
        if (const std::optional<LinkedAccount> account = site.claimLink(link, CancellationToken())) {
            std::ofstream(accountFile) << account->token << '\n';
            return account->token;
        }
    }
}

void printList(const std::filesystem::path& headset) {
    const std::filesystem::path levelsRoot = headset / "levels";
    ImportQueue queue(levelsRoot, headset / "imports.txt", {});
    queue.setAccountLevels(accountLevels(headset, levelsRoot, importedLevelNames(headset / "imports.txt")));
    queue.setSongs(findSongs({headset / "Songs", headset / "Music"}));
    for (const ImportEntry& entry : queue.entries()) {
        std::cout << "  " << entryTitle(entry).title << ": state " << static_cast<int>(entry.state) << ", level "
                  << queue.levelFolder(entry.song).filename().string() << '\n';
    }
}

}

void syncFolder(const std::string& address, const std::filesystem::path& headset, const SyncSettings& settings) {
    std::filesystem::create_directories(headset / "levels");
    CurlClient client(headset / "curl");
    AccountSite site(client, address);
    const std::string token = linkedToken(site, headset / "account.txt");
    const SyncPlaces places{
        .songs = {.downloads = headset / "Songs", .songs = {headset / "Songs", headset / "Music"}, .journal = headset / "synced.txt"},
        .levels = {.levels = headset / "levels",
                   .journals = headset,
                   .temporary = headset / "synced-level",
                   .importJournal = headset / "imports.txt"},
    };
    SyncResult result;
    syncAccount(site, token, settings, places, result, CancellationToken(), [](const std::string& step) { std::cout << step << '\n'; });
    std::cout << syncText(result, settings) << '\n';
    printList(headset);
}

}
