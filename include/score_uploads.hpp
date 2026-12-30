#pragma once

namespace autochart {

// Tells leaderboard mods whether they may upload scores, until it is said otherwise. Main thread only.
void allowScoreUploads(bool isAllowed);

}
