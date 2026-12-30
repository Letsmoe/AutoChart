#pragma once

#include "job.hpp"

namespace autochart::pc {

// Makes the level for a song and puts it among the game's.
JobAnswer generateLevelFor(const Json& request, const CancellationToken& cancellation, const ProgressCallback& reportProgress);

}
