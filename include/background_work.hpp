#pragma once

namespace autochart {

// Stops imports, searches and downloads while a level is played. Main thread only.
void pauseBackgroundWork();
void resumeBackgroundWork();

}
