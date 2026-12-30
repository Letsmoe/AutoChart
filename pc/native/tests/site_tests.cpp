// Run by pc/scripts/test-native.sh, which starts pc/tests/made_up_site.py and names its address. The made-up site is not
// encrypted, so only the build for a site on this computer talks to it.
#ifdef AUTOCHART_LOCAL_SITE
#include "autochart/path_text.hpp"
#include "autochart_ghost.h"
#include "autochart_play.h"
#include "library_client.hpp"
#include "testing.hpp"

#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <fstream>

namespace fs = std::filesystem;
using autochart::utf8Text;
using client::Ending;
using client::Json;

namespace {

const fs::path root = "build/pc/test-work/site";
const std::string token = "secret-token";

std::string siteAddress() {
    const char* address = std::getenv("AUTOCHART_TEST_SITE");
    CHECK(address != nullptr);
    return address;
}

Ending runSiteJob(const std::string& kind, Json request) {
    request["site"] = siteAddress();
    return client::runJob(kind, request);
}

Json search(const std::string& query) {
    const Ending ending = runSiteJob("communitySearch", {{"query", query}, {"page", 0}});
    CHECK(ending.state == AUTOCHART_JOB_SUCCEEDED);
    return ending.answer();
}

Ending install(const Json& level, const std::string& folderName) {
    fs::create_directories(root / folderName);
    return runSiteJob("communityInstall", {{"level", level},
                                           {"levelsFolder", utf8Text(root / folderName)},
                                           {"temporaryFolder", utf8Text(root / "download")},
                                           {"versions", utf8Text(root / "versions.txt")}});
}

bool holds(const std::string& text, const std::string& part) {
    return text.find(part) != std::string::npos;
}

Ending keepPlay(const std::string& levelFolderName) {
    const Json request{{"levelFolderName", levelFolderName},
                       {"versions", utf8Text(root / "versions.txt")},
                       {"playFolder", utf8Text(root / "plays")},
                       {"difficulty", "Hard"},
                       {"score", 1234},
                       {"isLeftHanded", false},
                       {"gameVersion", "1.47.0_38915"}};
    std::vector<AutoChartPlayFrame> frames;
    for (int index = 0; index < 120; index++) {
        const AutoChartPlayPose pose{.position = {0, 1.5f, 0}, .rotation = {0, 0, 0, 1}};
        frames.push_back({.seconds = index / 60.0, .head = pose, .leftSaber = pose, .rightSaber = pose});
    }
    const AutoChartPlayEvent cut{.kind = AUTOCHART_PLAY_CUT, .noteSeconds = 1, .seconds = 1, .saberSpeed = 9};
    char* error = nullptr;
    AutoChartJob* job = autochart_play_keep(request.dump().c_str(), frames.data(), static_cast<int64_t>(frames.size()), &cut, 1, &error);
    CHECK(client::takenText(error).empty() && job != nullptr);
    return client::endingOf(job);
}

AutoChartReplay* replayOf(Json request) {
    request["site"] = siteAddress();
    AutoChartJob* job = autochart_job_start("replay", request.dump().c_str(), nullptr);
    while (autochart_job_poll(job, nullptr, nullptr) == AUTOCHART_JOB_RUNNING) {
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    AutoChartReplay* replay = autochart_replay_take(job);
    autochart_job_release(job);
    return replay;
}

}

TEST(levelsOfTheSiteAreFound) {
    const Json answer = search("");
    CHECK(answer.at("levels").size() == 2 && answer.at("hasMore") == false);
    const Json level = search("J\xc3\xb3ga").at("levels").at(0);
    CHECK(level.at("title") == "J\xc3\xb3ga" && level.at("artist") == "Bj\xc3\xb6rk" && level.at("isAiGenerated") == true);
    CHECK(level.at("mapperText") == "Mapped by Mia, 80% like it" && level.at("licenceText") == "Song licence: CC BY 4.0");
    CHECK(level.at("difficulties").at(0).at("name") == "Hard");
    CHECK(level.at("difficulties").at(0).at("notes") == "300 notes, 3.1 per second");
    CHECK(level.at("folderName") == "Test Community ab1 v2");
}

TEST(aSearchCanBeCancelled) {
    const Json request{{"query", "slow"}, {"page", 0}, {"site", siteAddress()}};
    AutoChartJob* job = autochart_job_start("communitySearch", request.dump().c_str(), nullptr);
    std::this_thread::sleep_for(std::chrono::milliseconds(100));
    autochart_job_cancel(job);
    CHECK(client::endingOf(job).state == AUTOCHART_JOB_CANCELLED);
}

TEST(aSiteThatCannotBeReachedIsToldToThePlayer) {
    const Ending ending = client::runJob("communitySearch", {{"query", ""}, {"page", 0}, {"site", "http://127.0.0.1:1"}});
    CHECK(ending.state == AUTOCHART_JOB_FAILED && ending.result == "No connection. Check your internet");
}

TEST(coversOfTheSiteAreLoaded) {
    const std::string files = siteAddress() + "/api/files/";
    const Json covers = {{{"url", files + "cover.jpg"}, {"cover", utf8Text(root / "covers" / "1.jpg")}},
                         {{"url", files + "missing.jpg"}, {"cover", utf8Text(root / "covers" / "2.jpg")}},
                         {{"url", files + "moved.jpg"}, {"cover", utf8Text(root / "covers" / "3.jpg")}}};
    const Ending ending = runSiteJob("communityCovers", {{"covers", covers}});
    CHECK(ending.answer().at("loaded") == Json::array({true, false, false}));
    CHECK(fs::exists(root / "covers" / "1.jpg") && !fs::exists(root / "covers" / "2.jpg"));
}

TEST(aLevelOfTheSiteIsInstalled) {
    fs::remove_all(root / "Levels");
    const Ending ending = install(search("J\xc3\xb3ga").at("levels").at(0), "Levels");
    CHECK(ending.state == AUTOCHART_JOB_SUCCEEDED);
    const fs::path folder = root / "Levels" / "Test Community ab1 v2";
    CHECK(fs::exists(folder / "Info.dat") && fs::file_size(folder / "song.egg") == 384'000);
    CHECK(!fs::exists(root / "download"));
}

TEST(aDamagedDownloadIsNotInstalled) {
    fs::remove_all(root / "Damaged");
    const Ending ending = install(search("Damaged").at("levels").at(0), "Damaged");
    CHECK(ending.state == AUTOCHART_JOB_FAILED && ending.result == "The download is damaged. Try again");
    CHECK(fs::is_empty(root / "Damaged"));
}

TEST(aNewerVersionWaitsForTheNextStart) {
    fs::remove_all(root / "update");
    const Json update = runSiteJob("updateLook", {{"gameVersion", "1.47.0"}}).answer().at("update");
    CHECK(update.at("version") == "99.0.0" && update.at("notes") == "New stages" && update.at("needsOtherMods") == false);
    const Ending ending = runSiteJob("updateInstall", {{"update", update},
                                                       {"pendingFolder", utf8Text(root / "update" / "Pending")},
                                                       {"temporaryFolder", utf8Text(root / "update" / "work")}});
    CHECK(ending.state == AUTOCHART_JOB_SUCCEEDED);
    CHECK(fs::file_size(root / "update/Pending/Libs/Native/autochart-engine.dll") == 6 && !fs::exists(root / "update/work"));
    CHECK(fs::exists(root / "update/Pending/Plugins/AutoChart.dll"));
}

TEST(aLeaderboardHoldsTheOwnPlaceWithAnAccount) {
    const Json request{{"level", "ab1"}, {"difficulty", "Hard"}};
    const Json board = runSiteJob("leaderboard", request).answer();
    CHECK(board.at("stars") == 3.5 && !board.contains("own"));
    CHECK(board.at("places").at(0).at("player") == "1. Mia" && board.at("places").at(0).at("score") == "94.31%");
    const Json own = runSiteJob("leaderboard", {{"level", "ab1"}, {"difficulty", "Hard"}, {"token", token}}).answer().at("own");
    CHECK(own.at("place") == 12 && own.at("score") == "50.00%, being checked");
    CHECK(runSiteJob("leaderboard", {{"level", "ab1"}, {"difficulty", "Easy"}}).result == "This level has no leaderboard yet");
}

TEST(anAccountIsLinkedWithACode) {
    const Json link = runSiteJob("accountStartLink", Json::object()).answer();
    CHECK(link.at("code") == "ABCD2345");
    const Json account = runSiteJob("accountWaitForLink", {{"secret", link.at("secret")}, {"secondsBetweenQuestions", 0.1}}).answer();
    CHECK(account.at("token") == token && account.at("name") == "Mia");
    CHECK(runSiteJob("accountWaitForLink", {{"secret", "x"}, {"secondsBetweenQuestions", 0.1}}).result ==
          "The code has expired. Try again");
    CHECK(runSiteJob("accountEndLink", {{"token", token}}).state == AUTOCHART_JOB_SUCCEEDED);
}

TEST(theSongsOfTheAccountArrive) {
    fs::remove_all(root / "account");
    Json request{{"token", token},
                 {"isDownloading", true},
                 {"isUploading", false},
                 {"songFolders", {utf8Text(root / "account" / "Songs")}},
                 {"dataFolder", utf8Text(root / "account")},
                 {"levelsFolder", utf8Text(root / "account" / "Levels")},
                 {"importJournal", utf8Text(root / "account" / "imports.txt")}};
    fs::create_directories(root / "account" / "Songs");
    fs::create_directories(root / "account" / "Levels");
    const Json answer = runSiteJob("accountSync", request).answer();
    CHECK(answer.at("songsDownloaded") == 1 && answer.at("isUnlinked") == false);
    CHECK(fs::file_size(root / "account" / "Songs" / autochart::utf8Path("J\xc3\xb3ga.mp3")) == 384'000);
    request["token"] = "old";
    CHECK(runSiteJob("accountSync", request).answer().at("isUnlinked") == true);
}

TEST(aPlayIsKeptAndSent) {
    fs::remove_all(root / "plays");
    fs::remove_all(root / "Played");
    CHECK(install(search("J\xc3\xb3ga").at("levels").at(0), "Played").state == AUTOCHART_JOB_SUCCEEDED);
    CHECK(keepPlay("Some other level").answer().at("isKept") == false);
    CHECK(keepPlay("Test Community ab1 v2").answer().at("isKept") == true);
    const Json request{{"token", token}, {"playFolder", utf8Text(root / "plays")}};
    const Json answer = runSiteJob("accountPlays", request).answer();
    CHECK(answer.at("takesPart") == true && answer.at("sent") == 1 && answer.at("refused") == 0 && answer.at("waiting") == 0);
}

TEST(theReplayOfASentPlayMakesAGhost) {
    const Json level = search("J\xc3\xb3ga").at("levels").at(0);
    Json request{{"token", ""}, {"playId", "p1"}, {"linkCode", "d1"}, {"levelHash", level.at("archiveSha256")}, {"difficulty", "Hard"}};
    AutoChartReplay* replay = replayOf(request);
    CHECK(replay != nullptr);
    AutoChartGhost* ghost = autochart_ghost_open(replay, 0, 0);
    autochart_replay_release(replay);
    AutoChartGhostMoment moment{};
    autochart_ghost_at(ghost, 1, &moment);
    CHECK(moment.isShown == 1 && std::abs(moment.leftSaber.position[1] - 1.5f) < 0.01f);
    autochart_ghost_at(ghost, 30, &moment);
    CHECK(moment.isShown == 0);
    autochart_ghost_close(ghost);

    request["levelHash"] = "another";
    CHECK(replayOf(request) == nullptr);
    CHECK(runSiteJob("replay", request).answer().at("refusal") == "The replay is of another level");
    request["playId"] = "gone";
    request["linkCode"] = "";
    CHECK(runSiteJob("replay", request).answer().contains("refusal"));
}

TEST(opponentsAndDaresArrive) {
    const Json choices = runSiteJob("raceChoices", {{"token", ""}, {"level", "ab1"}, {"difficulty", "Hard"}}).answer();
    CHECK(choices.at("friends").at(0).at("name") == "Ben" && choices.at("others").at(0).at("playId") == "p2");
    CHECK(!choices.contains("own"));
    const Json dare = runSiteJob("dareSent", {{"token", token}}).answer();
    CHECK(dare.at("level").at("id") == "ab1" && dare.at("difficulty") == "Hard");
    CHECK(dare.at("opponent").at("scoreToBeat") == 1000 && dare.at("opponent").at("linkCode") == "d1");
    CHECK(holds(runSiteJob("dareLink", {{"token", token}, {"playId", "p1"}}).answer().at("address").get<std::string>(), "/beat/abc"));
}

TEST(playlistsAndSuggestionsArrive) {
    const Json playlists = runSiteJob("playlists", {{"token", token}}).answer().at("playlists");
    CHECK(playlists.at(0).at("title") == "Evening" && playlists.at(0).at("countText") == "1 level");
    CHECK(playlists.at(0).at("levels").at(0).at("id") == "ab1");
    CHECK(runSiteJob("playlists", {{"token", "old"}}).answer().at("isUnlinked") == true);

    const Json look = runSiteJob("workoutLook", {{"token", token}, {"levels", Json::array({"Z:\\missing"})}}).answer();
    CHECK(look.at("stars") == 4.2 && look.at("suggestions").at(0).at("stars") == 4.5);
    CHECK(look.at("charts") == Json::array({Json::array()}));
    CHECK(runSiteJob("workoutLook", {{"token", ""}, {"levels", Json::array()}}).answer().at("suggestions").empty());
}

TEST(theChallengeArrivesAndTakesVotes) {
    const Json signedOut = runSiteJob("challenge", {{"token", ""}}).answer();
    CHECK(!signedOut.contains("ballot") && holds(signedOut.at("challenge").at("hint").get<std::string>(), "Sign in"));
    const Json answer = runSiteJob("challenge", {{"token", token}}).answer();
    CHECK(answer.at("challenge").at("isVoting") == true && answer.at("challenge").at("entries").at(0).at("text") == "");
    CHECK(answer.at("ballot").at("vote") == "" && answer.at("ballot").at("ownLevel") == "ab2");
    CHECK(runSiteJob("challengeVote", {{"token", token}, {"level", "ab1"}}).answer().at("vote") == "ab1");
    CHECK(runSiteJob("challengeVote", {{"token", token}, {"level", "ab2"}}).result == "You cannot vote for your own level");
}

TEST(friendsAreListedAndAsked) {
    const Json list = runSiteJob("friendList", {{"token", token}}).answer();
    CHECK(list.at("isOffered") == true && list.at("friends").at(0).at("letter") == 'B');
    CHECK(list.at("requests").at(0).at("name") == "Carl");
    const Json play = runSiteJob("friendPlays", {{"token", token}, {"friend", "ben1"}, {"name", "Ben"}}).answer().at("plays").at(0);
    CHECK(play.at("text") == "Hard: Ben 95%, you 90%" && play.at("beatsYou") == true);
    const Json found = runSiteJob("friendSearch", {{"token", token}, {"name", "dan"}}).answer().at("players").at(0);
    CHECK(found.at("relation") == "Sent" && !found.at("relationText").get<std::string>().empty());
    CHECK(runSiteJob("friendAct", {{"token", token}, {"player", "dan1"}, {"action", "Remove"}}).answer().at("relation") == "None");
    CHECK(runSiteJob("friendAct", {{"token", token}, {"player", "dan1"}, {"action", "Hug"}}).state == AUTOCHART_JOB_FAILED);
    CHECK(runSiteJob("friendList", {{"token", "old"}}).answer().at("isUnlinked") == true);
}

#endif
