#pragma once

#include "job.hpp"

// The jobs that autochart_pc.h describes under playlists, workouts, the weekly challenge, friends and races.
namespace autochart::pc {

JobAnswer loadPlaylists(const Json& request, const CancellationToken& cancellation, const ProgressCallback& reportProgress);
JobAnswer lookForWorkout(const Json& request, const CancellationToken& cancellation, const ProgressCallback& reportProgress);

JobAnswer loadChallenge(const Json& request, const CancellationToken& cancellation, const ProgressCallback& reportProgress);
JobAnswer voteInChallenge(const Json& request, const CancellationToken& cancellation, const ProgressCallback& reportProgress);

JobAnswer listFriends(const Json& request, const CancellationToken& cancellation, const ProgressCallback& reportProgress);
JobAnswer loadFriendPlays(const Json& request, const CancellationToken& cancellation, const ProgressCallback& reportProgress);
JobAnswer findPlayers(const Json& request, const CancellationToken& cancellation, const ProgressCallback& reportProgress);
JobAnswer actOnFriend(const Json& request, const CancellationToken& cancellation, const ProgressCallback& reportProgress);

JobAnswer loadRaceChoices(const Json& request, const CancellationToken& cancellation, const ProgressCallback& reportProgress);
JobAnswer loadReplay(const Json& request, const CancellationToken& cancellation, const ProgressCallback& reportProgress);
JobAnswer loadSentDare(const Json& request, const CancellationToken& cancellation, const ProgressCallback& reportProgress);
JobAnswer makeDareLink(const Json& request, const CancellationToken& cancellation, const ProgressCallback& reportProgress);

}
