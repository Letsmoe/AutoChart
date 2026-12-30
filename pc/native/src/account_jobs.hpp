#pragma once

#include "job.hpp"

// The jobs that autochart_pc.h describes under the player's account on the site.
namespace autochart::pc {

JobAnswer startLink(const Json& request, const CancellationToken& cancellation, const ProgressCallback& reportProgress);
JobAnswer waitForLink(const Json& request, const CancellationToken& cancellation, const ProgressCallback& reportProgress);
JobAnswer endLink(const Json& request, const CancellationToken& cancellation, const ProgressCallback& reportProgress);
JobAnswer syncSongsAndLevels(const Json& request, const CancellationToken& cancellation, const ProgressCallback& reportProgress);
JobAnswer sendPlays(const Json& request, const CancellationToken& cancellation, const ProgressCallback& reportProgress);

}
