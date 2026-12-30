#pragma once

#include "job.hpp"

// The jobs that autochart_pc.h describes under the levels of the site.
namespace autochart::pc {

JobAnswer searchCommunity(const Json& request, const CancellationToken& cancellation, const ProgressCallback& reportProgress);
JobAnswer loadCommunityCovers(const Json& request, const CancellationToken& cancellation, const ProgressCallback& reportProgress);
JobAnswer installCommunityLevel(const Json& request, const CancellationToken& cancellation, const ProgressCallback& reportProgress);
JobAnswer loadLeaderboard(const Json& request, const CancellationToken& cancellation, const ProgressCallback& reportProgress);

}
