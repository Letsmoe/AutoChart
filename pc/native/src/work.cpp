#include "work.hpp"

#include "account_jobs.hpp"
#include "autochart/errors.hpp"
#include "autochart/level_songs.hpp"
#include "autochart/path_text.hpp"
#include "autochart/song_library.hpp"
#include "community_jobs.hpp"
#include "covers.hpp"
#include "feature_jobs.hpp"
#include "level_generation.hpp"
#include "saber_jobs.hpp"
#include "song_decoder.hpp"
#include "update_jobs.hpp"

#include <map>

namespace autochart::pc {
namespace {

using Work = JobAnswer (*)(const Json&, const CancellationToken&, const ProgressCallback&);

struct JobKind {
    Work work;
    JobPriority priority;
};

std::vector<std::filesystem::path> pathsIn(const Json& names) {
    std::vector<std::filesystem::path> paths;
    for (const Json& name : names) {
        paths.push_back(utf8Path(name.get<std::string>()));
    }
    return paths;
}

JobAnswer findSongFiles(const Json& request, const CancellationToken&, const ProgressCallback&) {
    Json songs = Json::array();
    for (const std::filesystem::path& song : findSongs(pathsIn(request.at("folders")))) {
        songs.push_back(utf8Text(song));
    }
    return {.content = {{"songs", songs}}, .samples = {}};
}

bool isUpToDate(const std::filesystem::path& cover, const std::filesystem::path& song) {
    std::error_code failure;
    const auto coverTime = std::filesystem::last_write_time(cover, failure);
    if (failure) {
        return false;
    }
    const auto sourceTime = std::filesystem::last_write_time(findSidecarCover(song).value_or(song), failure);
    return !failure && coverTime >= sourceTime;
}

// Answers for each song whether it has a cover, in the same order.
JobAnswer prepareCovers(const Json& request, const CancellationToken& cancellation, const ProgressCallback&) {
    Json found = Json::array();
    for (const Json& entry : request.at("songs")) {
        cancellation.throwIfCancelled();
        const std::filesystem::path song = utf8Path(entry.at("song").get<std::string>());
        const std::filesystem::path cover = utf8Path(entry.at("cover").get<std::string>());
        std::filesystem::create_directories(cover.parent_path());
        found.push_back(isUpToDate(cover, song) || writeCover(song, cover));
    }
    return {.content = {{"found", found}}, .samples = {}};
}

JobAnswer loadPreview(const Json& request, const CancellationToken& cancellation, const ProgressCallback&) {
    const std::filesystem::path song = utf8Path(request.at("song").get<std::string>());
    const StereoAudio audio = decodePreview(song, request.at("seconds").get<double>(), cancellation);
    return {.content = {{"sampleRate", audio.sampleRate}, {"channels", 2}}, .samples = interleaved(audio)};
}

JobAnswer takeSongOfLevel(const Json& request, const CancellationToken&, const ProgressCallback&) {
    const std::filesystem::path song =
        takeSong(utf8Path(request.at("levelFolder").get<std::string>()), utf8Path(request.at("songFolder").get<std::string>()));
    return {.content = {{"song", utf8Text(song)}}, .samples = {}};
}

const std::map<std::string, JobKind>& jobKinds() {
    static const std::map<std::string, JobKind> kinds{
        {"generate", {generateLevelFor, JobPriority::Lowest}},
        {"findSongs", {findSongFiles, JobPriority::BelowNormal}},
        {"covers", {prepareCovers, JobPriority::Lowest}},
        {"preview", {loadPreview, JobPriority::BelowNormal}},
        {"takeSong", {takeSongOfLevel, JobPriority::BelowNormal}},
        {"communitySearch", {searchCommunity, JobPriority::BelowNormal}},
        {"communityCovers", {loadCommunityCovers, JobPriority::Lowest}},
        {"communityInstall", {installCommunityLevel, JobPriority::BelowNormal}},
        {"leaderboard", {loadLeaderboard, JobPriority::BelowNormal}},
        {"accountStartLink", {startLink, JobPriority::BelowNormal}},
        {"accountWaitForLink", {waitForLink, JobPriority::BelowNormal}},
        {"accountEndLink", {endLink, JobPriority::BelowNormal}},
        {"accountSync", {syncSongsAndLevels, JobPriority::Lowest}},
        {"accountPlays", {sendPlays, JobPriority::Lowest}},
        {"playlists", {loadPlaylists, JobPriority::Lowest}},
        {"workoutLook", {lookForWorkout, JobPriority::BelowNormal}},
        {"challenge", {loadChallenge, JobPriority::Lowest}},
        {"challengeVote", {voteInChallenge, JobPriority::BelowNormal}},
        {"friendList", {listFriends, JobPriority::BelowNormal}},
        {"friendPlays", {loadFriendPlays, JobPriority::BelowNormal}},
        {"friendSearch", {findPlayers, JobPriority::BelowNormal}},
        {"friendAct", {actOnFriend, JobPriority::BelowNormal}},
        {"raceChoices", {loadRaceChoices, JobPriority::BelowNormal}},
        {"replay", {loadReplay, JobPriority::BelowNormal}},
        {"dareSent", {loadSentDare, JobPriority::Lowest}},
        {"dareLink", {makeDareLink, JobPriority::BelowNormal}},
        {"saberSearch", {searchSabers, JobPriority::BelowNormal}},
        {"saberInstall", {installSaber, JobPriority::BelowNormal}},
        {"updateLook", {lookForUpdate, JobPriority::Lowest}},
        {"updateInstall", {installUpdate, JobPriority::BelowNormal}},
    };
    return kinds;
}

}

std::unique_ptr<Job> startJob(const std::string& kind, const Json& request) {
    const auto found = jobKinds().find(kind);
    if (found == jobKinds().end()) {
        throw UserError("There is no job called " + kind + ".");
    }
    const Work work = found->second.work;
    return std::make_unique<Job>(
        [work, request](const CancellationToken& cancellation, const ProgressCallback& reportProgress) {
            return work(request, cancellation, reportProgress);
        },
        found->second.priority);
}

}
